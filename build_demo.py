"""Build a self-contained simulation. No network connections or local service."""
from pathlib import Path
from html import escape
import argparse
import json
import re
import subprocess

root=Path(__file__).resolve().parent
def read(name):
    return (root/name).read_text(encoding='utf-8-sig')

def heating_seed(path):
    """Only anonymous, binned rates and sustained peaks go into the local demo."""
    program = """
const Session=require('./session.js'), h=new Session().history;
if(!h.import(require('fs').readFileSync(0,'utf8')))process.exit(1);
const rates=[];
for(const x of h.rates){
 const water=Math.floor(x.water/5)*5+2.5,air=Math.floor(x.air/10)*10;
 let band=rates.find(b=>b.key===x.key&&b.air===air&&b.water===water&&b.legacy===x.legacy);
 if(!band)rates.push(band={key:x.key,water,air,legacy:x.legacy,values:[]});
 band.values.push(x.rate);
}
for(const b of rates){
 b.values.sort((a,b)=>a-b);
 b.rate=+b.values[Math.floor(b.values.length/2)].toFixed(3);
 delete b.values;
}
const peaks=h.peaks.map(({key,air,peak,legacy,reached})=>({key,air:Math.round(air/5)*5,peak:Math.round(peak),legacy,reached}));
process.stdout.write(JSON.stringify({rates,peaks}));
"""
    if path.stat().st_size>16*1024*1024:
        raise ValueError('History file too large')
    seed=subprocess.run(['node','-e',program],input=path.read_bytes(),
                        cwd=root,stdout=subprocess.PIPE,check=True).stdout
    return json.dumps(json.loads(seed),allow_nan=False).replace('<',r'\u003c')

def build(history=None):
    html=read('index.html')
    studio=html[html.index('<section id="knob"'):html.index('<section id="history"')]
    studio=studio.replace('id="knob" hidden','id="knob"').replace('<div class="mode"><button>Demo</button><button>Live</button></div>','')
    studio=studio.replace('Knob prototype','Knob simulator')
    js=read('dial.js')
    js=js[:js.index('  const p=panels.find')]+js[js.index(' }\n const status='):]
    js=re.sub(r' async function loadDays\(\).*? function browse\(', ' function loadDays(){}\n function browse(',js,flags=re.S)
    assert 'fetch(' not in js
    # Preserve paragraphs and let the license wrap to the width of the screen.
    license_text=re.sub(r'(?<!\n)\n(?!\n)', ' ', read('LICENSE').strip())
    return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'none'; base-uri 'none'; form-action 'none'">
<title>Waterline · Offline knob demo</title><style>
{read('style.css')}
{read('extra.css')}
main.wrap{{padding-block:clamp(14px,4vh,56px)}}.wrap{{width:min(1100px,94%)}}footer{{flex-wrap:wrap;margin:0 4px}}.brand svg{{width:36px;height:36px;stroke:none}}.lock{{color:#265d71}}
footer details{{flex-basis:100%;border:0}}footer summary{{display:list-item;list-style:revert;color:#006771;padding:3px 0}}footer pre{{white-space:pre-wrap;font:inherit;line-height:1.5}}
</style></head><body>
<header><div class="wrap bar"><div class="brand">{read('logo.svg')}Waterline</div><span class="product">Pool &amp; spa</span><div class="lock">Offline demo</div></div></header>
<main class="wrap">{studio}
<footer><span>Tap a control or click empty glass to press the display.</span><span>Drag or scroll to rotate &nbsp; · &nbsp; ← → &nbsp; Rotate &nbsp; · &nbsp; Esc &nbsp; Back</span>
<details><summary>Credits and MIT License</summary>
<p>Waterline was designed by Bob Pritchett. The Wi-Fi and video QR codes were generated with node-qrcode 1.5.4 (MIT, copyright © 2012 Ryan Day).</p>
<pre>{escape(license_text)}</pre></details></footer>
</main>
<script>
{read('session.js')}
{('DialSession.heatingSeed='+heating_seed(history)+';') if history else ''}
{js}
dial.sync([]);
</script></body></html>"""

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--history',type=Path,help='Seed the default simulation from a private knob history CSV')
    (root/'Waterline-demo.html').write_text(build(parser.parse_args().history),encoding='utf-8')
