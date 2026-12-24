"""Session-only telemetry. Any existing SQLite archive is opened read-only."""
import csv
from threading import Lock
import io
import logging
from math import isfinite
import sqlite3
import time
from contextlib import closing
from datetime import datetime, timezone
from pathlib import Path
from water import number

PATH = Path(__file__).resolve().parent / "local" / "waterline.sqlite3"
DAY = 86400

def _archive(path, cutoff):
    try:
        path.stat()
    except FileNotFoundError:
        return {}
    data = {}
    with closing(sqlite3.connect(path.resolve().as_uri()+'?mode=ro',uri=True,timeout=1)) as db:
        rows = db.execute('SELECT * FROM readings WHERE tick>=?',(cutoff,))
        if len(rows.description) != 12:
            raise ValueError('Unexpected archive schema')
        for row in rows:
            tick, host, stamp, units, *values = row
            if (not isinstance(host,str) or (units is not None and not isinstance(units,str))
                    or tick is None or any(v is not None and
                    (not isinstance(v,(int,float)) or not isfinite(v)) for v in (tick,stamp,*values))):
                raise ValueError('Invalid archive row')
            # Require valid CSV timestamps before merging anything into the session.
            for t in (tick,stamp):
                if t is not None:
                    datetime.fromtimestamp(t,timezone.utc)
            data[tick,host] = row
    return data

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

    def history(self, days=7, path=None):
        """Return merged samples and whether an existing archive failed to load."""
        if path is None:
            path = PATH
        cutoff = time.time()-days*DAY
        unavailable = False
        try:
            data = _archive(path,cutoff)
        except (OSError, sqlite3.Error, ValueError, OverflowError) as error:
            logging.warning('Archive unavailable (%s), showing session samples only.',type(error).__name__)
            data = {}
            unavailable = True
        with self.lock:
            data.update((k,v) for k,v in self.samples.items() if k[0]>=cutoff)
        return [data[k] for k in sorted(data)], unavailable

    def rows(self, days=7, path=None):
        return self.history(days,path)[0]

session = SessionLog()

def export(rows=None):
    out = io.StringIO()
    writer = csv.writer(out)
    writer.writerow(['minute_utc','panel_ip','observed_utc','units','air','solar',
                     'pool_or_filtration','primary_target','primary_heat_request',
                     'spa_or_therapy','spa_target','spa_heat_request'])
    def utc(t):
        return datetime.fromtimestamp(t,timezone.utc).isoformat(timespec='seconds') if t else ''
    if rows is None:
        rows = session.rows(30)
    for tick,host,stamp,*values in rows:
        writer.writerow([utc(tick),host,utc(stamp),*values])
    return out.getvalue().encode()
