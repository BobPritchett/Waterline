"""Run with python -m unittest -v. Only mock panels and a loopback test server."""
import http.client
import json
import threading
import time
import unittest
from unittest.mock import patch, MagicMock

import dashboard as web
from intellicenter import Panel, Reader, _read

PANELS = (Panel('Test A', '192.0.2.1', False), Panel('Test B', '192.0.2.2', True))

class Tests(unittest.TestCase):
    def test_fragmented_and_malformed_frames(self):
        sock = MagicMock()
        def reply(mid):
            return json.dumps(dict(command='SendParamList',response=200,messageID=mid,
                                   objectList=[{'name':'Café'}]),ensure_ascii=False).encode()
        first, second = reply('first'), reply('second')
        # No newline after the first reply. The same TCP read starts a
        # notification split in a UTF-8 character. Only the next read ends it.
        split = second.index(b'\xc3')+1
        sock.recv.side_effect = [b'bad\r\n[]\n0\r\n\xff\n'+first+b'{"name":"\xc3',
                                 b'\xa9"}'+second[:split],second[split:]]
        buffer = bytearray()
        with patch('intellicenter.uuid.uuid4',side_effect=['first','second']):
            self.assertEqual(_read(sock,[],time.monotonic()+3,buffer),[{'name':'Café'}])
            self.assertEqual(buffer,b'{"name":"\xc3')
            self.assertEqual(_read(sock,[],time.monotonic()+3,buffer),[{'name':'Café'}])
        self.assertFalse(buffer)

    def test_reply_bounds_and_matching_errors(self):
        sock = MagicMock()
        sock.recv.return_value = b'{"messageID":"a","command":"SendParamList","response":"500"}\n'
        with patch('intellicenter.uuid.uuid4',return_value='a'), self.assertRaises(ValueError):
            _read(sock,[],time.monotonic()+3)
        sock.recv.reset_mock()
        sock.recv.side_effect = lambda n: b'!' * n
        with self.assertRaises(OSError):
            _read(sock,[],time.monotonic()+3)
        self.assertLessEqual(sum(c.args[0] for c in sock.recv.call_args_list),512000)

    def test_wire_protocol(self):
        sock = MagicMock()
        inbound = []
        sent = []
        def capture(raw):
            cmd=json.loads(raw)
            sent.append(cmd)
            self.assertEqual(set(cmd),{'messageID','command','condition','objectList'})
            self.assertEqual(cmd['command'],'GetParamList')
            self.assertEqual(cmd['condition'],'')
            for obj in cmd['objectList']:
                self.assertEqual(set(obj),{'objnam','keys'})
                self.assertIsInstance(obj['keys'],list)
            if cmd['objectList'][0]['objnam']=='ALL':
                self.assertEqual(cmd['objectList'][0]['keys'],['OBJTYP','SUBTYP'])
                rows=[{'objnam':'B1101','params':{'OBJTYP':'BODY','SUBTYP':'POOL'}},
                      {'objnam':'U0000','params':{'OBJTYP':'PERMIT'}}]
            else:
                self.assertEqual([o['objnam'] for o in cmd['objectList']],['B1101'])
                rows=[{'objnam':'B1101','params':{'SNAME':'Pool','TEMP':'TEMP','STATUS':'ON','EXTRA':'excluded'}}]
            response=json.dumps(dict(command='SendParamList',response='200',messageID=cmd['messageID'],objectList=rows)).encode()
            inbound.extend([b'{"messageID":"unrelated"}\r\n'+response[:27],response[27:]])
        sock.sendall.side_effect=capture
        sock.recv.side_effect=lambda n:inbound.pop(0)
        with patch('intellicenter.socket.create_connection') as connect:
            connect.return_value.__enter__.return_value=sock
            reader=Reader(PANELS[0])
            self.assertEqual(reader.snapshot(),[dict(id='B1101',kind='BODY',sub='POOL',SNAME='Pool',STATUS='ON')])
            reader.snapshot()
            self.assertEqual(len(sent),3)
            self.assertEqual(len({r['messageID'] for r in sent}),3)

    def test_cache_and_disconnect(self):
        m=web.Monitor(PANELS[0])
        with patch.object(m.reader,'snapshot',side_effect=[[{'kind':'PUMP'}],TimeoutError(),[{'kind':'VALVE'}]]) as read:
            first=m.get()
            self.assertTrue(first['online'])
            self.assertEqual(first,m.get())
            self.assertEqual(read.call_count,1)
            m.next_read=0
            with self.assertLogs(level='WARNING'):
                stale=m.get()
            self.assertFalse(stale['online'])
            self.assertEqual(first['updated'],stale['updated'])
            self.assertEqual(first['devices'],stale['devices'])
            m.next_read=0
            self.assertTrue(m.get()['online'])
            self.assertEqual(m.get()['devices'],[{'kind':'VALVE'}])

    def test_observation_time(self):
        history=web.WaterHistory()
        o=dict(kind='BODY',id='B1202',STATUS='OFF',TEMP='89',LSTTMP='102')
        self.assertFalse(history.observe([o],10,True)['samples'])
        o.update(STATUS='ON',TEMP='96')
        history.observe([o],20,True)
        o.update(STATUS='OFF',TEMP='89',LSTTMP='97')
        sample=history.observe([o],1100,True)['samples']['B1202']
        self.assertEqual((sample['value'],sample['at']),(96,20))

    def test_heat_watch(self):
        history=web.WaterHistory()
        o=dict(kind='BODY',id='B1202',STATUS='ON',TEMP='89',LOTMP='104',HTMODE='1')
        def poll(t):
            return history.observe([o],t,True)['watch'].get('B1202')
        for t in range(0,900,30):
            self.assertFalse(poll(t)['stalled'])
        self.assertTrue(poll(900)['stalled'])
        o['TEMP']='90'
        self.assertFalse(poll(930)['stalled'])
        self.assertEqual(poll(1100)['seconds'],0)
        o['TEMP']='104'
        self.assertIsNone(poll(1130))
        o.update(TEMP='87',HTMODE='0')
        self.assertIsNone(poll(1160))
        o.update(HTMODE='1',STATUS='OFF')
        self.assertIsNone(poll(1190))
        o.update(STATUS='ON',TEMP='255')
        self.assertIsNone(poll(1220))

    def test_http_boundary(self):
        with web.ThreadingHTTPServer(('127.0.0.1',0),web.Dashboard) as server, patch.object(web.Monitor,'get',return_value={}) as get:
            server.monitors = [web.Monitor(p) for p in PANELS]
            server.workers = self.enterContext(web.ThreadPoolExecutor(max_workers=2))
            thread=threading.Thread(target=server.serve_forever,daemon=True)
            thread.start()
            try:
                def status(method='GET',path='/api/status',**headers):
                    c=http.client.HTTPConnection(*server.server_address,timeout=3)
                    c.request(method,path,headers={'Host':f'127.0.0.1:{web.PORT}',**headers})
                    r=c.getresponse()
                    r.read()
                    c.close()
                    return r.status
                for method in ('POST','PUT','PATCH','DELETE','OPTIONS','CONNECT'):
                    self.assertEqual(status(method),501)
                self.assertEqual(status(path='/api/status?host=x'),404)
                self.assertEqual(status(path='/api/command'),404)
                self.assertEqual(status(path='/intellicenter.py'),404)
                for private in ('/local/panels.json', '/local/SITE.md', '/local/waterline.sqlite3', '/.git/config'):
                    self.assertEqual(status(path=private),404)
                self.assertEqual(status(Host='wrong.invalid'),403)
                self.assertEqual(status(**{'Sec-Fetch-Site':'cross-site'}),403)
                get.assert_not_called()
                self.assertEqual(status(),200)
                self.assertEqual(get.call_count,len(PANELS))
            finally:
                server.shutdown()
                thread.join()

if __name__=='__main__':
    unittest.main()
