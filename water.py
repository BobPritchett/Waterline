"""Per-panel, in-memory observations. No network access."""
from collections import deque
from math import isfinite


def number(value):
    try:
        n = float(value)
    except (ValueError, TypeError):
        return None
    return n if isfinite(n) and -50 <= n <= 150 else None


class WaterHistory:
    def __init__(self):
        self.last = {}
        self.windows = {}

    def observe(self, devices, now, master):
        units = next((o.get('MODE') for o in devices if o['kind']=='SYSTEM'), None)
        readings, watch, windows = {}, {}, {}
        for body in devices:
            if body['kind'] != 'BODY':
                continue
            key = body['id']
            temp = number(body.get('TEMP')) if body.get('STATUS') == 'ON' else None
            if temp is not None:
                self.last[key] = dict(at=now, value=temp, units=units)
            sample = self.last.get(key)
            if sample and sample['units']==units and sample['at']<=now:
                readings[key] = sample
            target = number(body.get('LOTMP'))
            if not (master and temp is not None and target is not None and
                    temp < target and body.get('HTMODE') in ('1','4')):
                continue
            # A sustained demand is evidence of a request only. Compare water
            # temperatures across uninterrupted samples in this same mode.
            identity = (key, units, target, body.get('HTSRC'), body['HTMODE'])
            points = self.windows.get(identity, deque())
            if points and not 0 < now-points[-1][0] <= 90:
                points.clear()
            points.append((now,temp))
            while len(points)>1 and points[1][0] <= now-900:
                points.popleft()
            windows[identity] = points
            elapsed = int(now-points[0][0])
            delta = round(temp-points[0][1], 2)
            watch[key] = dict(seconds=elapsed, change=delta, stalled=elapsed>=900 and delta<=0)
        self.windows = windows
        return dict(samples=readings, watch=watch)

class Forecast:
    """Least-squares slope during a single uninterrupted heat request."""
    def __init__(self):
        self.runs = {}

    def update(self, devices, now):
        out, runs = {}, {}
        units = next((o.get('MODE') for o in devices if o['kind']=='SYSTEM'), None)
        for b in devices:
            if b['kind']!='BODY' or b.get('STATUS')!='ON':
                continue
            key = b['id']
            t, target = number(b.get('TEMP')), number(b.get('LOTMP'))
            if t is None or target is None:
                continue
            requested = b.get('HTMODE') in ('1','4')
            # Enabled heat can cycle off while holding a target. A stale
            # setpoint alone says nothing about the current heating mode.
            disabled = b.get('MODE') == '1' or b.get('HTSRC') == '00000'
            holding = b.get('HTMODE') == '0' and b.get('MODE') and b.get('HTSRC')
            if disabled or not (requested or holding):
                out[key] = {'state':'idle'}
                continue
            if t>=target:
                out[key] = {'state':'at'}
                continue
            if not requested:
                out[key] = {'state':'idle'}
                continue
            identity = (key, units, target, b.get('HTSRC'), b['HTMODE'])
            points = self.runs.get(identity, deque())
            if points and not 0<now-points[-1][0]<=95:
                points.clear()
            points.append((now,t))
            while now-points[0][0]>2700:
                points.popleft()
            runs[identity] = points
            span = now-points[0][0]
            out[key] = {'state':'learning','seconds':int(span)}
            if span<300 or len(points)<6:
                continue
            # Reject a falling or flat recent window even after earlier gains.
            recent = next(v for at,v in points if now-at<=900)
            if t<=points[0][1] or t<=recent:
                out[key] = {'state':'flat'}
                continue
            center = sum(at for at,v in points)/len(points)
            rate = 3600*sum((at-center)*(v-t) for at,v in points)/sum((at-center)**2 for at,v in points)
            if rate<=0 or (target-t)/rate>24:
                out[key] = {'state':'uncertain'}
                continue
            out[key] = dict(state='warming', rate=round(rate,2), seconds=int(span),
                            eta=round(now+(target-t)*3600/rate))
        self.runs = runs
        return out
