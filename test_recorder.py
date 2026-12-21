import unittest
from tempfile import TemporaryDirectory
from pathlib import Path
import time
import recorder
from water import Forecast

class Tests(unittest.TestCase):
    def setUp(self):
        self.devices = [dict(kind='SYSTEM', MODE='ENGLISH'),
            dict(kind='BODY',sub='POOL',id='B1101',STATUS='OFF',TEMP='90',LSTTMP='78'),
            dict(kind='BODY',sub='SPA',id='B1202',STATUS='ON',TEMP='90',LOTMP='104',HTMODE='1'),
            dict(kind='SENSE',sub='AIR',STATUS='OK',PROBE='64')]

    def test_db(self):
        t=int(time.time()//60)*60
        panel=dict(online=True,updated=t,host='test',devices=self.devices)
        with TemporaryDirectory(dir=Path(__file__).parent) as temp:
            path=Path(temp)/'test.db'
            log = recorder.SessionLog()
            log.capture([panel],t-31*recorder.DAY)
            log.capture([panel],t-60)
            log.capture([panel],t-60)
            log.capture([dict(panel,online=False)],t)
            a,b=log.rows(60,path)
            self.assertFalse(path.exists())
            self.assertEqual(tuple(a[4:]),(64,None,None,None,0,90,104,1))
            self.assertIsNone(b[2])
            self.assertIsNone(b[4])
            self.assertIsNone(b[9])

    def test_idle_shutdown(self):
        from dashboard import run_until_idle, ThreadingHTTPServer, Dashboard
        with ThreadingHTTPServer(('127.0.0.1',0), Dashboard) as server:
            start = time.monotonic()
            run_until_idle(server,0.05)
            self.assertGreaterEqual(time.monotonic()-start,0.05)

    def test_eta(self):
        f=Forecast()
        def poll(i):
            return f.update(self.devices,60*i).get('B1202')
        for i in range(6):
            self.devices[2]['TEMP']=90+i/2
            result=poll(i)
        self.assertAlmostEqual(result['rate'],30)
        self.assertEqual(result['eta'],28*60)
        for i in range(6,22):
            result=poll(i)
        self.assertEqual(result['state'],'flat')
        self.assertEqual(poll(24)['state'],'learning')
        self.devices[2]['LOTMP']=92
        self.assertEqual(poll(25)['state'],'at')
        self.devices[2].update(LOTMP=102,HTMODE='0')
        self.assertEqual(poll(26)['state'],'idle')
        self.devices[2]['STATUS']='OFF'
        self.assertIsNone(poll(27))
