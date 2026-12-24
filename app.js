'use strict';
const $ = s => document.querySelector(s);
const paths = {
 dial:'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M12 6v5M6 14l2-1m10 1-2-1',
 chart:'M3 4v16h18M6 15l5-6 4 3 6-8',
 lock:'M5 10h14v11H5z M8 10V7a4 4 0 0 1 8 0v3 M12 14v3',
 refresh:'M20 10a8 8 0 1 0 0 5 M20 4v6h-6',
 grid:'M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z',
 calendar:'M4 5h16v16H4zM4 10h16M8 3v4m8-4v4m-8 7h2m4 0h2m-8 3h2',
 box:'M3 7l9-5 9 5v10l-9 5-9-5zM3 7l9 5 9-5M12 12v10M8 4l9 5',
 search:'M17 10a7 7 0 1 1-14 0 7 7 0 1 1 14 0zm-2 5 6 6',
 air:'M2 8h10a3 3 0 1 0-3-3M3 12h16a2.5 2.5 0 1 0-2-4M4 16h9a3 3 0 1 1-3 3',
 pump:'M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0M12 12Q6 6 12 3M12 12q6-6 9 0M12 12q6 6 0 9M12 12q-6 6-9 0',
 filter:'M2 4h20l-8 9v6l-4 2v-8z',
 light:'M9 17c0-4-4-4-4-9a7 7 0 0 1 14 0c0 5-4 5-4 9zM10 21h4',
 fire:'M12 2c1 7-7 7-7 13a7 7 0 0 0 14 0c0-4-2-6-3-7 0 3-2 4-2 4 1-4 1-6-2-10z',
 wave:'M2 8q2 3 5 0t5 0 5 0 5 0M2 14q2 3 5 0t5 0 5 0 5 0',
 clock:'M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0M12 7v5l3 2',
 sensor:'M9 14V5a3 3 0 0 1 6 0v9a5 5 0 1 1-6 0M12 17V9',
 arrow:'M9 6l6 6-6 6',
 bolt:'M13 2L4 14h7l-1 8 10-13h-8z'
};
const icon = name => '<svg aria-hidden="true" viewBox="0 0 24 24"><path d="'+paths[name]+'"/></svg>';
document.querySelectorAll('[data-icon]').forEach(el=>el.innerHTML=icon(el.dataset.icon));
const esc = v => String(v??'—').replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;');
const num = v => v != null && v!=='' && Number.isFinite(+v) && +v!==65535 ? Number(v).toLocaleString('en-US'):'—';
const degrees = (v,u) => num(v)==='—'||+v===255 ? '—' : num(v)+'°'+u;
const clock = s => new Date(s*1000).toLocaleTimeString('en-US',{hour:'numeric',minute:'2-digit',second:'2-digit'});
const title = o => o?.displayName||o?.SNAME||o?.id;
const byKind = (p,k) => p.devices.filter(o=>o.kind===k);
const find = (p,id) => p.devices.find(o=>o.id===id);
const unit = p => ({ENGLISH:'F',METRIC:'C'})[byKind(p,'SYSTEM')[0]?.MODE]||'';
const light = o => /INTELLI|GLOW|MAGIC|LIGHT|COLOR|LITBR/i.test(o.sub)||/light/i.test(o.SNAME);
const virtual = o => o.id.startsWith('X')||o.sub==='ALL';
function badge(value,active=false) {
 return '<span class="badge '+(active?'active':'')+'">'+esc(value)+'</span>';
}
function state(v) {
 return badge(({ON:'On',OFF:'Off',OK:'OK',PERMIT:'Permitted'})[v]||v||'Unknown',v==='ON'||v==='OK');
}
function pumpState(o) {
 return num(o.RPM)==='—'?'Unknown':+o.RPM>0?'Running':'Stopped';
}
function heat(o) {
 if(o.STATUS==='OFF') return 'Off';
 return ({'0':o.MODE==='1'?'Off':'Idle','1':'Heat requested','4':'Heat requested','9':'Cool requested'})[o.HTMODE]||'Unknown';
}
function observed(p,o,now=Date.now()/1000) {
 const sample=p.samples?.[o.id];
 if(!sample||sample.at>now)return {value:null,label:'No timed reading',when:'No timed reading available'};
 const age=now-sample.at, mins=Math.floor(age/60);
 const when=new Date(sample.at*1000).toLocaleString('en-US',{month:'short',day:'numeric',hour:'numeric',minute:'2-digit',second:'2-digit'});
 const current=p.online&&o.STATUS==='ON'&&sample.at===p.updated&&age<90;
 const label=current?'Current':age>900?'Over 15 min':mins?'Last · '+mins+' min ago':'Last · <1 min';
 return {value:age<=900?sample.value:null,label,when,current};
}
function temperature(p,o) {
 const u=unit(p), r=observed(p,o);
 const label=p.therapy?(o.sub==='SPA'?'Therapy':'Filtration'):title(o);
 return `<div class="temp"><div class="body-name">${esc(label)}</div>
 <div class="number">${num(r.value)}<small>${r.value==null?'':'°'+u}</small></div>
 <div class="reading" title="${esc(r.when)}">${r.current?'<i></i>':icon('clock')}${esc(r.label)}</div>
 <div class="target">Target ${degrees(o.LOTMP,u)}</div></div>`;
}
function heatWatch(p) {
 if(!p.therapy)return '';
 const entries=Object.entries(p.watch||{});
 let note='';
 if(p.online) for(const [id,w] of entries) {
  const label=esc(title(find(p,id))), mins=Math.floor(w.seconds/60);
  const diff=(w.change>0?'+':'')+w.change+'°'+unit(p);
  note+=w.stalled?
   '<strong role="alert">'+label+' · No net temperature rise in 15 min</strong>Heat requested below target. Check the heater display for faults. ':
   '<strong>'+label+' · Heat requested</strong>'+(mins?('Water change over '+mins+' min · '+diff+'. '):'Collecting readings. ');
 }
 if(!p.online)note='Temperature monitoring paused. ';
 return '<div class="watch '+(p.online&&entries.some(([,w])=>w.stalled)?'alert':'')+'">'+icon('fire')+
 '<div>'+note+'Burner status and heater faults are unavailable. <span title="Waterline checks for a 15-minute period without net warming while below target. Keep this tab visible to track warming.">Tracking while the dashboard is visible.</span></div></div>';
}
function banner(p) {
 const air=byKind(p,'SENSE').find(o=>o.sub==='AIR');
 return `<div class="banner"><div class="ripple"></div>
 <img class="art" src="/${p.therapy?'spa':'pool'}.svg" alt="">
 <div class="panelhead"><h2>${esc(p.name)}</h2><span class="connection"><i></i>${p.online?'Online':'Offline'}</span>
 ${air?`<span class="air">${icon('air')} Air ${degrees(air.PROBE,unit(p))}</span>`:''}</div>
 <div class="temps">${byKind(p,'BODY').map(o=>temperature(p,o)).join('')}</div></div>`;
}
const heading=(name,i)=>'<h3>'+icon(i)+name+'</h3>';
function row(name,value,sub=''){
 return `<div class="row"><div>${esc(name)}${sub?'<small>'+esc(sub)+'</small>':''}</div>${value}</div>`;
}
function overview(p) {
 const bodies=byKind(p,'BODY'), circuits=byKind(p,'CIRCUIT').filter(o=>!virtual(o));
 const pumps=byKind(p,'PUMP');
 const lights=circuits.filter(light);
 const features=circuits.filter(o=>!light(o)&&!bodies.some(b=>b.FILTER===o.id)&&!/^AUX /i.test(o.SNAME)&&o.sub!=='FRZ');
 const run=pumps.map(o=>`<div class="pump"><div><b>${esc(title(o))}</b>${badge(pumpState(o),pumpState(o)==='Running')}</div>
 <span>${num(o.RPM)} <small>RPM</small></span><span>${num(o.GPM)} <small>GPM</small></span><span>${num(o.PWR)} <small>W</small></span></div>`).join('');
 const sensor=byKind(p,'SENSE').filter(o=>o.sub!=='AIR');
 const circulating=bodies.some(b=>b.STATUS==='ON');
 const pressure=p.devices.find(o=>o.kind==='PRESS'||o.kind==='FILTER');
 const pressureValue=pressure?.PSI;
 const circuitRow=o=>row(title(o),state(o.STATUS),light(o)&&o.USE?({BLUER:'Blue',WHITER:'White'})[o.USE]||o.USE:'');
 return `<div class="content">
 ${heading('Pumps','pump')}${run||'<p>No pump telemetry</p>'}
 <div class="pair"><section>${heading('Filter circuits','filter')}
 ${bodies.map(o=>row(title(o),state(find(p,o.FILTER)?.STATUS))).join('')}</section>
 <section>${heading('Heating','fire')}
 ${bodies.map(o=>row(title(o),badge(heat(o)),o.MODE==='1'?'Heat disabled':title(find(p,o.HTSRC)))).join('')}</section></div>
 <div class="pair"><section>${heading('Lighting','light')}${lights.map(circuitRow).join('')||'<p>No lights</p>'}</section>
 <section>${heading('Features','wave')}${features.map(circuitRow).join('')||'<p>No features</p>'}</section></div>
 ${heading('Sensors','sensor')}
 ${sensor.map(o=>row(title(o),o.sub==='POOL'&&!circulating?'<span class="muted">No active mode</span>':'<b>'+degrees(o.PROBE,unit(p))+'</b>',o.STATUS!=='OK'?o.STATUS:'')).join('')}
 ${row('Filter pressure',pressureValue?num(pressureValue)+' psi':'<span class="muted">Not reported</span>')}
 <button class="all" data-view="equipment">View all equipment ${icon('arrow')}</button></div>`;
}
const categories={BODY:'Water modes',PUMP:'Pumps',SENSE:'Sensors',HEATER:'Heaters',CIRCUIT:'Circuits',FILTER:'Filters',PRESS:'Pressure',VALVE:'Valves',EXTINSTR:'External inputs',REMOTE:'Remotes',REMBTN:'Remote buttons',PMPCIRC:'Pump assignments',SYSTEM:'Controller',PANEL:'Panels',MODULE:'Modules',CHEM:'Chemistry',CHLOR:'Chlorination',GROUP:'Groups',LIGHT:'Lights'};
function category(o) {
 if(o.kind==='CIRCUIT') return virtual(o)?'Virtual circuits':light(o)?'Lights':'Circuits';
 return categories[o.kind]||o.kind;
}
const labels={STATUS:'Panel status',SNAME:'Panel name',TEMP:'Shared water reading',LOTMP:'Heat target',HITMP:'Cool target',HTMODE:'Thermal state code',HTSRC:'Heat source',FILTER:'Filter circuit',VOL:'Volume',MODE:'Mode',USE:'Color program',SHOMNU:'Menu flags',PWR:'Power (W)',PROBE:'Probe',VER:'Version',SERVICE:'Service mode',READY:'Ready',BODY:'Water modes',PARENT:'Parent',SELECT:'Units',SPEED:'Assigned speed',CIRCUIT:'Circuit',PANID:'Panel type'};
function detail(p,o) {
 const name=o.kind==='SYSTEM'?'IntelliCenter':o.kind==='PRESS'?'Filter pressure':title(o);
 const fields=Object.entries(o).filter(([k])=>!['kind','id','sub','LSTTMP','displayName'].includes(k)&&!(o.kind==='BODY'&&k==='TEMP')).map(([k,v])=>{
  const ref=find(p,v);
  const value=ref?.SNAME&&['CIRCUIT','PARENT','FILTER','HTSRC'].includes(k)?v+' · '+title(ref):v;
  return '<dt>'+esc(labels[k]||k)+'</dt><dd>'+esc(value)+'</dd>';
 }).join('');
 let value=o.STATUS?state(o.STATUS):'';
 if(o.kind==='PUMP') value=num(o.RPM)+' RPM';
 if(o.kind==='BODY'){
  const r=observed(p,o);
  value=(r.value==null?'':degrees(r.value,unit(p))+' · ')+esc(r.label);
 }
 if(o.kind==='SENSE') value=degrees(o.PROBE,unit(p));
 if(o.kind==='HEATER') value=o.sub==='GENERIC'?'Burner unverified':o.READY==='ON'?'Panel ready':o.READY==='OFF'?'Not ready':'';
 if(o.kind==='PMPCIRC') value=num(o.SPEED)+' '+esc(o.SELECT);
 if(o.kind==='SYSTEM') value=esc(o.SERVICE);
 return `<details data-id="${o.id}"><summary>${icon('arrow')}<span>${esc(name)}<small>${esc(o.id)} ${esc(o.sub)}</small></span><span>${value}</span></summary>
 <dl>${o.kind==='BODY'?'<dt>Last observed</dt><dd>'+esc(observed(p,o).when)+'</dd>':''}${fields||'<dt>Reading</dt><dd>Not reported</dd>'}</dl></details>`;
}
function equipment(p) {
 const term=$('#search').value.trim().toLowerCase(), chosen=$('#category').value;
 const items=p.devices.filter(o=>o.kind!=='SCHED'&&(!chosen||category(o)===chosen)&&[category(o),o.id,o.sub,title(o),o.kind==='PRESS'?'filter pressure':''].join(' ').toLowerCase().includes(term));
 const groups=[...new Set(items.map(category))];
 return '<div class="content">'+(groups.map(g=>'<h3>'+esc(g)+'</h3>'+items.filter(o=>category(o)===g).map(o=>detail(p,o)).join('')).join('')||'<p>No matching equipment</p>')+'</div>';
}
function scheduleTime(type,t) {
 if(type!=='ABSTIM'||!t) return type||'—';
 const [h,m]=t.split(',');
 return (+h%12||12)+':'+m+(+h<12?' AM':' PM');
}
function schedules(p) {
 return '<div class="content">'+heading('Controller schedules','calendar')+
 (byKind(p,'SCHED').map(o=>{
 const start=scheduleTime(o.START,o.TIME),end=scheduleTime(o.STOP,o.TIMOUT);
 const days=o.SINGLE==='ON'?'Once':o.DAY==='MTWRFAU'?'Daily':o.DAY||'—';
 return row(title(o),badge(o.STATUS==='ON'?'Enabled':o.STATUS==='OFF'?'Disabled':'Unknown',o.STATUS==='ON'),days+' · '+start+' – '+end+(o.START==='ABSTIM'&&o.STOP==='ABSTIM'&&o.TIMOUT<o.TIME?' next day':'')+(o.HEATER==='HOLD'?' · Keep heat setting':''));
 }).join('')||'<p>No schedules</p>')+'<p>Times follow the controller clock. Enabled schedules may be outside their run window.</p></div>';
}
let data=[], busy=false, view='overview', lastSuccess=0;
function render() {
 $('#count').textContent=data.filter(p=>p.online).length+' of '+data.length+' controllers online';
 if(view==='history'){charts.load(data);return}
 if(view==='knob'){dial.sync(data);return}
 const focused=document.activeElement.closest('details');
 const oldFocus=focused?[focused.closest('article').id,focused.dataset.id]:null;
 const open=new Set([...document.querySelectorAll('details[open]')].map(d=>d.closest('article').id+d.dataset.id));
 $('#panels').innerHTML=data.map((p,i)=>`<article id="panel${i}" class="${p.therapy?'spa':''} ${p.online?'':'offline'}">
 ${!p.online?'<div class="warning">'+(p.updated?'Offline · Saved readings from '+new Date(p.updated*1000).toLocaleString():'Controller unavailable · Retrying automatically')+'</div>':''}
 ${view==='overview'?banner(p):'<div class="simple"><h2>'+esc(p.name)+'</h2><span>'+esc(p.host)+'</span></div>'}
 ${view==='overview'?estimate(p):''}
 ${p.devices.length?heatWatch(p):''}
 ${p.devices.length?({overview,equipment,schedules})[view](p):''}
 <div class="foot"><span>${esc(p.host)}</span><span>${p.updated?'Read at '+clock(p.updated):'Waiting for panel'}</span></div>
 </article>`).join('');
 document.querySelectorAll('details').forEach(d=>{d.open=open.has(d.closest('article').id+d.dataset.id)});
 if(oldFocus)document.querySelector('#'+oldFocus[0]+' details[data-id="'+oldFocus[1]+'"] summary')?.focus({preventScroll:true});
 $('#count').textContent=data.filter(p=>p.online).length+' of '+data.length+' controllers online';
}
function navigate() {
 view=['equipment','schedules','knob','history'].includes(location.hash.slice(1))?location.hash.slice(1):'overview';
 document.querySelectorAll('nav button').forEach(b=>b.setAttribute('aria-pressed',String(b.dataset.view===view)));
 $('#tools').hidden=view!=='equipment';
 $('#history').hidden=view!=='history';
 $('#knob').hidden=view!=='knob';
 $('#panels').hidden=$('.switch').hidden=view==='knob'||view==='history';
 if(view==='knob'&&!data.length)dial.sync([]);
 if(data.length)render();
}
document.addEventListener('click',e=>{
 const b=e.target.closest('[data-view]');
 if(!b)return;
 location.hash=b.dataset.view;
 window.scrollTo(0,0);
});
window.addEventListener('hashchange',navigate);
document.querySelectorAll('.switch button').forEach(button=>button.addEventListener('click',()=>{
 document.querySelectorAll('.switch button').forEach(b=>b.setAttribute('aria-pressed',String(b===button)));
 $('#panels').dataset.show=button.dataset.show;
}));
$('#search').addEventListener('input',render);
$('#category').addEventListener('change',render);
async function refresh(){
 if(busy)return;
 busy=true;
 $('#refresh').disabled=true;
 $('#fresh').textContent='Reading panels…';
 try {
  const resp=await fetch('/api/status',{signal:AbortSignal.timeout(15000)});
  if(!resp.ok)throw Error();
  data=await resp.json();
  for(const panel of data){
   const selector=panel.therapy?'spa':'pool';
   $('.switch [data-show="'+selector+'"]').textContent=panel.name;
  }
  const cats=[...new Set(data.flatMap(p=>p.devices.filter(o=>o.kind!=='SCHED').map(category)))].sort();
  const old=$('#category').value;
  $('#category').replaceChildren(new Option('All categories',''),...cats.map(c=>new Option(c,c)));
  if(cats.includes(old))$('#category').value=old;
  lastSuccess=Date.now();
  $('#notice').hidden=true;
  $('#fresh').textContent=data.every(p=>p.online)?'Updated '+clock(Math.max(...data.map(p=>p.updated))):'Some readings unavailable';
  render();
 } catch {
  $('#notice').textContent='Live dashboard offline. Open Start Waterline.cmd to reconnect after idle shutdown. Demo is still available.';
  $('#notice').hidden=false;
  $('#fresh').textContent='Disconnected';
  if(data.length){data.forEach(p=>p.online=false);render()}
  else $('#panels').textContent='';
 } finally {
  busy=false;
  $('#refresh').disabled=false;
 }
}
$('#history select').addEventListener('change',()=>charts.show(data));
$('#refresh').addEventListener('click',refresh);
document.addEventListener('visibilitychange',()=>{if(!document.hidden&&Date.now()-lastSuccess>15000){if(data.length)render();refresh()}});
navigate();
refresh();
setInterval(()=>{if(!document.hidden)refresh()},30000);
