"""Session-only telemetry. Any existing SQLite archive is opened read-only."""
import csv
from threading import Lock
import io
import sqlite3
import time
from contextlib import closing
from datetime import datetime, timezone
from pathlib import Path
from water import number

PATH = Path(__file__).resolve().parent / "local" / "waterline.sqlite3"
DAY = 86400

def make_row(p, tick):
    # Only record active readings. LSTTMP and the inactive mode's shared probe
    # are never historical measurements for that mode.
    devices = p["devices"] if p["online"] else []
    def sensor(sub):
        return next((number(o.get('PROBE')) for o in devices if o['kind']=='SENSE'
                     and o['sub']==sub and o.get('STATUS')=='OK'), None)
    units = next((o.get('MODE') for o in devices if o['kind']=='SYSTEM'), None)
    row = [tick, p['host'], p['updated'] if p['online'] else None, units, sensor('AIR'), sensor('SOLAR')]
    for sub in ('POOL','SPA'):
        o = next((d for d in devices if d['kind']=='BODY' and d['sub']==sub), {})
        active = o.get('STATUS')=='ON'
        row.extend([number(o.get('TEMP')) if active else None, number(o.get('LOTMP')),
                    int(active and o.get('HTMODE') in ('1','4'))])
    return row

class SessionLog:
    def __init__(self):
        self.samples = {}
        self.lock = Lock()

    def capture(self, panels, now):
        tick = int(now//60)*60
        with self.lock:
            for p in panels:
                key = (tick,p['host'])
                if key not in self.samples or not self.samples[key][2]:
                    self.samples[key] = make_row(p,tick)
            cutoff = tick-7*DAY
            while self.samples and next(iter(self.samples))[0] < cutoff:
                self.samples.pop(next(iter(self.samples)))

    def rows(self, days=7, path=PATH):
        cutoff = time.time()-days*DAY
        data = {}
        if path.exists():
            with closing(sqlite3.connect(path.resolve().as_uri()+'?mode=ro',uri=True)) as db:
                data = {(r[0],r[1]):r for r in db.execute(
                    'SELECT * FROM readings WHERE tick>=?',(cutoff,))}
        with self.lock:
            data.update((k,v) for k,v in self.samples.items() if k[0]>=cutoff)
        return [data[k] for k in sorted(data)]

session = SessionLog()

def export():
    out = io.StringIO()
    writer = csv.writer(out)
    writer.writerow(['minute_utc','panel_ip','observed_utc','units','air','solar',
                     'pool_or_filtration','primary_target','primary_heat_request',
                     'spa_or_therapy','spa_target','spa_heat_request'])
    def utc(t):
        return datetime.fromtimestamp(t,timezone.utc).isoformat(timespec='seconds') if t else ''
    for tick,host,stamp,*values in session.rows(30):
        writer.writerow([utc(tick),host,utc(stamp),*values])
    return out.getvalue().encode()
