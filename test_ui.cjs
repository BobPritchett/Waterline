// Optional front-end tests. Run with node test_ui.cjs, using only local fixtures.
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const ui=fs.readFileSync(__dirname+'/app.js','utf8');
const elements = new Map();
function querySelector(s) {
 if(!elements.has(s))elements.set(s,{value:'',addEventListener(){},replaceChildren(){}});
 return elements.get(s);
}
const ctx={estimate:()=>"",document:{querySelector,querySelectorAll:()=>[],activeElement:{closest:()=>null},addEventListener(){}},
 window:{addEventListener(){}},location:{hash:''},setInterval(){},fetch:()=>new Promise(()=>{}),AbortSignal};
vm.createContext(ctx);
vm.runInContext(ui,ctx);
const body={id:'B1202',kind:'BODY',sub:'SPA',SNAME:'Spa',TEMP:'89',LSTTMP:'100',LOTMP:'103',STATUS:'OFF'};
const p={online:true,name:'Example',devices:[body,{kind:'SYSTEM',MODE:'ENGLISH'},{id:'C0002',kind:'CIRCUIT',sub:'INTELLI',SNAME:'<em>Light</em>',STATUS:'OFF'}]};
assert.match(ctx.temperature(p,body),/No timed reading/);
assert.doesNotMatch(ctx.temperature(p,body),/100|89/);
p.updated=Date.now()/1000;
p.samples={B1202:{at:p.updated-300,value:98}};
assert.match(ctx.temperature(p,body),/98<small>°F/);
assert.match(ctx.temperature(p,body),/5 min ago/);
assert.equal(ctx.observed(p,body,p.updated+600).value,98);
assert.equal(ctx.observed(p,body,p.updated+601).value,null);
p.samples.B1202.at=p.updated-950;
assert.doesNotMatch(ctx.temperature(p,body),/98|100/);
assert.doesNotMatch(ctx.detail(p,body),/100<\/dd>/);
p.samples.B1202={at:p.updated,value:89};
assert.match(ctx.heatWatch({...p,therapy:true,watch:{B1202:{stalled:true,change:0,seconds:900}}}),/No net temperature rise/);
delete body.LSTTMP;
delete p.samples.B1202;
assert.doesNotMatch(ctx.temperature(p,body),/89/);
body.STATUS='ON';p.samples.B1202={at:p.updated,value:89};body.HTMODE='1';
assert.match(ctx.temperature(p,body),/89<small>°F/);
assert.equal(ctx.heat(body),'Heat requested');
assert.equal(ctx.pumpState({RPM:'0'}),'Stopped');
assert.equal(ctx.pumpState({}),'Unknown');
assert.match(ctx.overview(p),/&lt;em&gt;Light/);
assert.match(ctx.overview(p),/Not reported/);
p.online=false;
assert.match(ctx.temperature(p,body),/Last ·/);
querySelector('#search').value='light';
assert.match(ctx.equipment(p),/C0002/);
assert.doesNotMatch(ctx.equipment(p),/B1202/);
p.devices.push({kind:'SCHED',SNAME:'Pool',START:'ABSTIM',STOP:'ABSTIM',TIME:'09,30,00',TIMOUT:'04,15,00',STATUS:'ON',DAY:'MTWRFAU'});
assert.match(ctx.schedules(p),/Daily · 9:30 AM – 4:15 AM next day/);
console.log('Temperature, offline labels, heating, pump, escaping, search and schedule checks passed.');
