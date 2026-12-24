"""Loopback-only dashboard. No device commands, hosts or query parameters from HTTP."""
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import logging
from pathlib import Path
import sys
from threading import Lock
import time
import webbrowser
from intellicenter import load_panels, Reader
from water import WaterHistory, Forecast
import recorder

PORT = 8765
URL = f'http://127.0.0.1:{PORT}'
ROOT = Path(__file__).resolve().parent
FILES = {**{'/'+f:(f,'text/javascript') for f in ('trends.js','dial.js','session.js')},
         '/extra.css':('extra.css','text/css'), '/':('index.html','text/html'), '/app.js':('app.js','text/javascript'),
         '/style.css':('style.css','text/css'), '/pool.svg':('pool.svg','image/svg+xml'),
         '/spa.svg':('spa.svg','image/svg+xml'), '/logo.svg':('logo.svg','image/svg+xml')}

class Monitor:
    def __init__(self,panel):
        self.reader = Reader(panel)
        self.history = WaterHistory()
        self.forecast = Forecast()
        self.state = dict(name=panel.name, host=panel.host, therapy=panel.therapy,
                          online=False, updated=None, devices=[])
        self.lock = Lock()
        self.next_read = 0

    def get(self):
        with self.lock:
            if time.monotonic() >= self.next_read:
                try:
                    data = self.reader.snapshot()
                    aliases = self.reader.panel.aliases
                    for device in data:
                        if device.get('SNAME') in aliases:
                            device['displayName'] = aliases[device['SNAME']]
                    now = time.time()
                    observed = self.history.observe(data,now,self.reader.panel.therapy)
                    self.state = dict(self.state, online=True, updated=now, devices=data, forecast=self.forecast.update(data,now), **observed)
                except Exception as error:
                    logging.warning('%s unavailable (%s)', self.state['name'],type(error).__name__)
                    self.history.windows.clear()
                    self.forecast.runs.clear()
                    self.state = dict(self.state, online=False, watch={}, forecast={})
                self.next_read = time.monotonic()+10
            return self.state

IDLE_SECONDS = 90

def run_until_idle(server, timeout=IDLE_SECONDS):
    server.last_view = time.monotonic()
    server.timeout = min(1, timeout)
    while time.monotonic()-server.last_view < timeout:
        server.handle_request()

class Dashboard(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.headers.get('Host') not in (f'127.0.0.1:{PORT}',f'localhost:{PORT}'):
            return self.send_error(403)
        if self.headers.get('Sec-Fetch-Site') in ('cross-site','same-site'):
            return self.send_error(403)
        archive_failed = False
        if self.path == '/api/status':
            self.server.last_view = time.monotonic()
            panels = list(self.server.workers.map(Monitor.get, self.server.monitors))
            now = time.time()
            if all('host' in p for p in panels):
                recorder.session.capture(panels,now)
            body = json.dumps([dict(p, recorded=now) for p in panels]).encode()
            mime = 'application/json'
        elif self.path == '/history.csv':
            rows, archive_failed = recorder.session.history(30)
            body, mime = recorder.export(rows), 'text/csv'
        elif self.path == '/api/history':
            rows, archive_failed = recorder.session.history()
            body = json.dumps(rows,separators=(',',':')).encode()
            mime = 'application/json'
        elif self.path in FILES:
            if self.path == '/':
                self.server.last_view = time.monotonic()
            name,mime = FILES[self.path]
            body = (ROOT/name).read_bytes()
        else:
            return self.send_error(404)
        self.send_response(200)
        if archive_failed:
            self.send_header('X-Waterline-Archive','unavailable')
        if self.path == '/history.csv':
            suffix = 'session' if archive_failed else 'history'
            self.send_header('Content-Disposition',f'attachment; filename="Waterline-{suffix}.csv"')
        self.send_header('Content-Type',mime+'; charset=utf-8')
        self.send_header('Content-Length',str(len(body)))
        self.send_header('Cache-Control','no-store')
        self.send_header('X-Content-Type-Options','nosniff')
        self.send_header('Content-Security-Policy',"default-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'none'")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self,*args):
        pass

if __name__=='__main__':
    try:
        monitors = [Monitor(panel) for panel in load_panels()]
    except ValueError as error:
        sys.exit(f'Waterline configuration error. {error}')
    with ThreadPoolExecutor(max_workers=len(monitors)) as workers, ThreadingHTTPServer(('127.0.0.1', PORT), Dashboard) as server:
        server.monitors = monitors
        server.workers = workers
        print(f'Waterline is running at {URL}  |  Ctrl+C to stop',flush=True)
        print('Exits after 90 seconds without dashboard activity.',flush=True)
        if '--open' in sys.argv:
            webbrowser.open(URL)
        try:
            run_until_idle(server)
        except KeyboardInterrupt:
            pass
