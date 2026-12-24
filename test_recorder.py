import unittest
import sqlite3
from unittest.mock import patch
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

    def test_archive_failure_preserves_session_and_csv(self):
        t=int(time.time()//60)*60
        log=recorder.SessionLog()
        log.capture([dict(online=True,updated=t,host='test',devices=self.devices)],t)
        with TemporaryDirectory(dir=Path(__file__).parent) as temp:
            path=Path(temp)/'archive.db'
            with patch.object(recorder,'PATH',path),patch.object(recorder,'session',log):
                baseline, failed = log.history()
                self.assertFalse(failed)
                expected = recorder.export()
                self.assertIn(b',test,',expected)
                for data in (b'', b'not sqlite'):
                    path.write_bytes(data)
                    with self.assertLogs(level='WARNING'):
                        self.assertEqual(log.history(),(baseline,True))
                        self.assertEqual(log.rows(),baseline)
                        self.assertEqual(recorder.export(),expected)
                    self.assertEqual(path.read_bytes(),data)
                path.unlink()
                db=sqlite3.connect(path)
                try:
                    db.execute('CREATE TABLE readings (tick,host,stamp,units,air,solar,temp1,goal1,heat1,temp2,goal2,heat2)')
                    db.execute('INSERT INTO readings VALUES (?,?,?,?,?,?,?,?,?,?,?,?)',
                               recorder.make_row(dict(online=False,host='test'),t-60))
                    db.commit()
                finally:
                    db.close()
                rows,failed=log.history()
                self.assertFalse(failed)
                self.assertEqual([row[0] for row in rows],[t-60,t])
                db=sqlite3.connect(path)
                try:
                    db.execute("UPDATE readings SET tick='invalid'")
                    db.commit()
                finally:
                    db.close()
                with self.assertLogs(level='WARNING'):
                    self.assertEqual(log.history(),(baseline,True))
                    self.assertEqual(recorder.export(),expected)

    def test_disabled_heat_does_not_show_old_target(self):
        f=Forecast()
        body=self.devices[2]
        body.update(LOTMP='78',HTMODE='0',MODE='1',HTSRC='H0001')
        def state():
            return f.update(self.devices,0)['B1202']['state']
        self.assertEqual(state(),'idle')
        body['MODE']='2'
        self.assertEqual(state(),'at')  # Holding, even though the heater is idle.
        body['HTSRC']='00000'
        self.assertEqual(state(),'idle')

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
