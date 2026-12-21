"""The only device I/O for Waterline. No generic request or mutation API."""
import json
import re
import socket
import time
import uuid
from dataclasses import dataclass, field
from ipaddress import IPv4Address, IPv4Network
from pathlib import Path

CONFIG = Path(__file__).resolve().parent / 'local' / 'panels.json'
LAN = tuple(map(IPv4Network, ('10.0.0.0/8', '172.16.0.0/12', '192.168.0.0/16')))


@dataclass(frozen=True)
class Panel:
    name: str
    host: str
    therapy: bool
    aliases: dict[str, str] = field(default_factory=dict)


def load_panels(path=CONFIG):
    """Read explicit local targets. No discovery or network fallback."""
    try:
        config = json.loads(path.read_text(encoding='utf-8-sig'))
    except FileNotFoundError:
        raise ValueError('Copy panels.example.json to local/panels.json and fill in both LAN addresses.') from None
    except (OSError, ValueError):
        raise ValueError('Cannot read local/panels.json. Check permissions and JSON syntax.') from None
    if not isinstance(config, dict) or set(config) != {'shared', 'therapy'}:
        raise ValueError('Expected shared and therapy entries in local/panels.json.')
    panels = []
    for role in ('shared', 'therapy'):
        item = config[role]
        if not isinstance(item, dict) or set(item) - {'host', 'name', 'aliases'}:
            raise ValueError(f'Invalid {role} entry in local/panels.json.')
        name, host, aliases = item.get('name'), item.get('host'), item.get('aliases', {})
        if not isinstance(name, str) or not name.strip():
            raise ValueError(f'Provide a display name for {role}.')
        try:
            ip = IPv4Address(host) if isinstance(host, str) else None
        except ValueError:
            ip = None
        if ip is None or not any(ip in net for net in LAN):
            raise ValueError(f'Provide a private LAN IPv4 address for {role}.')
        if not isinstance(aliases, dict) or not all(isinstance(v, str) and v.strip() for v in aliases.values()):
            raise ValueError(f'Invalid display aliases for {role}.')
        panels.append(Panel(name.strip(), str(ip), role == 'therapy', aliases))
    if panels[0].host == panels[1].host:
        raise ValueError('Use a different address for each panel.')
    return tuple(panels)


# Inventory reads only type tags. Follow-up fields are fixed per equipment type.
FIELDS = {
    'SYSTEM': 'MODE SERVICE VER',
    'PANEL': 'SNAME PANID',
    'MODULE': 'SNAME VER',
    'BODY': 'SNAME STATUS FILTER TEMP LSTTMP LOTMP HITMP HTSRC HTMODE MODE VOL',
    'PUMP': 'SNAME STATUS RPM GPM PWR',
    'PMPCIRC': 'PARENT CIRCUIT SPEED SELECT',
    'CIRCUIT': 'SNAME STATUS USE SHOMNU',
    'SENSE': 'SNAME STATUS PROBE',
    'HEATER': 'SNAME STATUS READY BODY COMUART',
    'EXTINSTR': 'SNAME STATUS',
    'SCHED': 'SNAME STATUS START STOP TIME TIMOUT DAY SINGLE CIRCUIT HEATER MODE',
    'VALVE': 'SNAME CIRCUIT STATUS',
    'REMOTE': 'SNAME',
    'REMBTN': 'PARENT CIRCUIT',
    'PRESS': 'PSI PRESSURE PROBE',
    'FILTER': 'SNAME STATUS PSI PRESSURE',
    'CHEM': 'SNAME STATUS PH ORP SALT',
    'CHLOR': 'SNAME STATUS SALT',
    'GROUP': 'SNAME STATUS',
    'LIGHT': 'SNAME STATUS USE',
}

def inventory(rows):
    devices = {}
    for row in rows:
        key, p = row['objnam'], row['params']
        kind = p.get('OBJTYP')
        if kind not in FIELDS or not re.fullmatch(r'[A-Za-z_0-9]{5}', key):
            continue
        sub = p.get('SUBTYP', '')
        devices[key] = (kind, '' if sub == 'SUBTYP' else sub)
    if not any(k == 'BODY' for k, _ in devices.values()):
        raise ValueError('Missing body inventory')
    return devices

def _read(sock, items, deadline):
    # Construct the entire packet here. No browser values reach this function.
    message_id = str(uuid.uuid4())
    request = {'command':'GetParamList', 'messageID':message_id, 'condition':'',
               'objectList':[{'objnam':k,'keys':fields.split()} for k,fields in items]}
    sock.sendall(json.dumps(request,separators=(',',':')).encode('ascii') + b'\r\n')
    data = b''
    for _ in range(256):
        sock.settimeout(max(0.01, deadline - time.monotonic()))
        chunk = sock.recv(32768)
        if not chunk or len(data) > 512000 or time.monotonic() > deadline:
            raise OSError('Incomplete reply')
        data += chunk
        while data.strip():
            try:
                msg, end = json.JSONDecoder().raw_decode(data.decode().lstrip())
            except ValueError:
                break  # TCP can fragment JSON, even inside a UTF-8 character
            data = data.decode().lstrip()[end:].encode()
            if msg.get('messageID') != message_id:
                continue
            if msg.get('command') != 'SendParamList' or str(msg.get('response')) != '200':
                raise ValueError('Unexpected reply')
            return msg['objectList']
    raise OSError('No matching reply')

class Reader:
    def __init__(self, panel):
        self.panel = panel
        self.devices = {}
        self.discovered = 0

    def snapshot(self):
        deadline = time.monotonic()+9
        with socket.create_connection((self.panel.host,6681),timeout=3) as sock:
            if not self.devices or time.monotonic()-self.discovered > 600:
                self.devices = inventory(_read(sock, [('ALL','OBJTYP SUBTYP')], deadline))
                self.discovered = time.monotonic()
            objects = {}
            fields = [(key, FIELDS[kind]) for key,(kind,_) in self.devices.items()]
            # Keep each request short enough for the embedded controller.
            for i in range(0,len(fields),10):
                batch = fields[i:i+10]
                allowed = dict(batch)
                for row in _read(sock,batch,deadline):
                    key = row['objnam']
                    if key not in allowed:
                        continue
                    kind, sub = self.devices[key]
                    p = row['params']
                    clean = {k:p[k] for k in allowed[key].split()
                             if isinstance(p.get(k),str) and p[k] not in (k,'')}
                    objects[key] = dict(id=key,kind=kind,sub=sub,**clean)
        if set(objects) != set(self.devices):
            self.devices = {}
            raise ValueError('Partial equipment list')
        bodies = [o for o in objects.values() if o['kind']=='BODY']
        if any(o.get('STATUS') not in ('ON','OFF') for o in bodies):
            self.devices = {}
            raise ValueError('Invalid body status')
        return list(objects.values())
