"""Build a self-contained simulation. No network connections or local service."""
from pathlib import Path
import re

root=Path(__file__).resolve().parent
def read(name):
    return (root/name).read_text(encoding='utf-8-sig')

def build():
    html=read('index.html')
    studio=html[html.index('<section id="knob"'):html.index('<section id="history"')]
    studio=studio.replace('id="knob" hidden','id="knob"').replace('<button>Live</button>','')
    studio=studio.replace('Knob prototype','Knob simulator')
    js=read('dial.js')
    js=js[:js.index('  const p=panels.find')]+js[js.index(' }\n const status='):]
    js=re.sub(r' async function loadDays\(\).*? function browse\(', ' function loadDays(){}\n function browse(',js,flags=re.S)
    assert 'fetch(' not in js
    return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'none'; base-uri 'none'; form-action 'none'">
<title>Waterline · Offline knob demo</title><style>
{read('style.css')}
{read('extra.css')}
main.wrap{{padding-block:clamp(14px,5vh,60px)}}.brand svg{{width:36px;height:36px;stroke:none}}.mode button{{cursor:default}}.lock{{color:#265d71}}
</style></head><body>
<header><div class="wrap bar"><div class="brand">{read('logo.svg')}Waterline</div><span class="product">Pool &amp; spa</span><div class="lock">Offline demo</div></div></header>
<main class="wrap">{studio}
<footer>Example temperatures only · Push for the menu, then rotate to Light color or Daily log. Reloading resets the demo.</footer>
</main>
<script>
{read('session.js')}
{js}
dial.sync([]);
</script></body></html>"""

if __name__=='__main__':
    (root/'Waterline-demo.html').write_text(build(),encoding='utf-8')
