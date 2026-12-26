// Run the browser adapter with synthetic input and a controllable idle clock.
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const nodes=new Map(), dates=[],storage=new Map(),labels=[],pixels=[];
const noop=()=>{};
const context=new Proxy({
 fillText(text,x,y){if(y===60)dates.push([text,x]);labels.push([text,x,y])},
 fillRect(x,y,w,h){if(w===148||w===4&&h===4)pixels.push([x,y,w,h])},
 measureText:()=>({width:80}),
 createConicGradient:()=>({addColorStop:noop})
},{get:(o,k)=>o[k]??noop});
function node(selector){
 if(!nodes.has(selector))nodes.set(selector,{
  width:240,style:{setProperty(k,v){this[k]=v},removeProperty(k){delete this[k]}},classList:{toggle:noop},dataset:{},
  setAttribute(k,v){this[k]=v},addEventListener:noop,focus:noop,setPointerCapture:noop,
  replaceChildren:noop,querySelectorAll:()=>[],getContext:()=>context,
  getBoundingClientRect:()=>({left:0,top:0,width:240,height:240})
 });
 return nodes.get(selector);
}
let now=0,frame,wall=new Date(2026,4,1,12).getTime(),midnights=0;
const env=vm.createContext({
 Option:class {},DialSession:class extends require('./session.js'){
  constructor(start=wall,...args){super(start,...args)}
 },matchMedia:()=>({matches:true}),
 Date:class extends Date{
  static now(){return wall}
  setHours(...args){midnights++;return super.setHours(...args)}
 },
 document:{querySelector:node},performance:{now:()=>now},requestAnimationFrame:f=>frame=f,
 localStorage:{getItem:k=>storage.get(k)??null,setItem:(k,v)=>storage.set(k,v),removeItem:k=>storage.delete(k)}
});
vm.runInContext(fs.readFileSync(__dirname+'/dial.js','utf8')+'\ndial.sync([]);',env);
const knob=node('#knob .device'),glass=node('#knob canvas');
const check=re=>assert.match(glass['aria-label'],re);
const press=()=>node('#knob .push').onclick();
const wait=ms=>{now+=ms;frame(now)};
function turn(n){
 const direction=n>0?'right':'left';
 for(let i=0;i<Math.abs(n);i++)node('#knob .'+direction).onclick();
}
function tap(x,y,delay=0){
 const e={pointerId:1,button:0,clientX:x,clientY:y};
 knob.onpointerdown(e);now+=delay;knob.onpointerup(e);
}
wait(40000);assert.equal(node('#knob .push').textContent,'Press display');
assert.equal(glass.style.filter,'brightness(50%)');
press();check(/^Master Spa, .*Jets start/);assert.equal(glass.style.filter,'brightness(100%)');
press();wait(40000);tap(120,187);check(/^colors,/);tap(120,192);
wait(40000);turn(1);check(/^Pool Spa, Off$/);turn(-1);
wait(120000);assert.equal(glass.style.filter,'brightness(50%)');press();check(/^Master Spa, .*Jets start/);press();
tap(120,100);check(/^Master Spa, .*104° at ~12:22 pm/);
assert(labels.some(([s,x,y])=>s==='Press to stop'&&y===194));
assert(labels.some(([s,x,y])=>s==='spa'&&y===209));
tap(120,146,750);check(/^Master Spa, Off$/);
tap(120,187);turn(-10);check(/colors, Off/);
tap(120,110);check(/^Master Spa, Off/);tap(120,187);
turn(20);check(/colors, Restore/);tap(120,192);
turn(1);check(/^Pool Spa, Off/);
tap(120,172);check(/colors,/);tap(120,192);
turn(-1);check(/^Master Spa, Off/);
turn(-1);check(/Help, press/);
labels.length=0;
tap(120,108);check(/^Help, Back Watch video Using the dial/);
const helpLineY=line=>labels.findLast(([s])=>s===line)[2];
assert.equal(helpLineY('Watch video')-helpLineY('Back'),34);
assert.equal(helpLineY('Press to start or stop.')-helpLineY('Turn to pick a screen.'),22);
turn(3);
assert.equal(helpLineY('Press to start or stop.')-helpLineY('Turn to pick a screen.'),22);
turn(-2);tap(120,68);check(/^Watch video/);tap(120,207);
pixels.length=0;tap(120,96);check(/^Watch video, .*cwrHpvNtZOs/);
assert.deepEqual(pixels[0],[46,44,148,148]);
assert(pixels.length>300&&pixels.slice(1).every(([x,y,w,h])=>w===4&&h===4&&x>=62&&x<=174&&y>=60&&y<=172));
tap(120,207);check(/^Help, Back/);tap(120,96);press();check(/^Help, Back/);
turn(-2);check(/^Help, Back/);tap(120,68);check(/^Master Spa/);
turn(-1);press();tap(120,96);wait(15000);check(/^Master Spa, Off$/);
turn(-1);press();turn(100);check(/Back$/);tap(120,172);check(/^Master Spa/);
turn(-2);press();turn(12);check(/settings, Back/);
turn(-1);check(/settings, About/);tap(120,118);
check(/^About, Waterline, Browser simulator, Designed by Bob Pritchett, BobPritchett.com/);
turn(1);check(/MIT.*Bob Pritchett.*github/);turn(10);check(/NOTICES.md/);
turn(-10);check(/^About, Waterline, Browser/);tap(120,192);check(/settings, About/);
press();press();check(/settings, About/);press();wait(15000);check(/^Master Spa, Off$/);
turn(-2);press();
turn(-12);check(/settings, Daily log/);press();
// Entering the log groups once per local day. At 300x speed, refreshes
// append new minutes without reformatting the existing three days.
assert.equal(midnights,4);
node('#knob .speed').onchange({target:{value:'300'}});
for(let j=0;j<10;j++){wall+=500;wait(500)}
assert.equal(midnights,4);
wall+=144000;wait(500);assert.equal(midnights,5);
node('#knob .speed').onchange({target:{value:'1'}});
turn(-1);turn(-8);turn(10);
assert(dates.some(([t,x])=>t==='‹'&&x<120));
assert(dates.some(([t,x])=>t==='›'&&x>120));
assert(dates.filter(([,x])=>x===120).every(([t])=>!/[‹›]/.test(t)));
tap(120,205);press();check(/^Master Spa, .*Jets start/);
turn(2);wait(14000);check(/^Pool, Off/);
wait(1000);check(/^Master Spa/);
turn(-1);press();turn(3);wait(15000);check(/^Master Spa/);
wait(120000);assert.equal(glass.style.filter,'brightness(100%)');
turn(1);press();check(/^Pool Spa, .*Jets on/);
wait(15000);check(/^Master Spa/);
wait(15000);check(/^Pool Spa/);
wait(10000);tap(81,163);wait(6000);check(/^Pool Spa, .*air on/);
wait(9000);check(/^Master Spa/);
press();wait(15000);check(/^Pool Spa/);
press();turn(1);press();wait(30000);assert.equal(glass.style.filter,'brightness(70%)');
check(/^Pool, .*89°/);
turn(2);press();wait(15000);check(/^Pool, .*89°/);
// The light selection survives a spa stop. The base only follows applied
// programs on a running spa, independently of heating and color preview.
const lighting=(on,color)=>{
 assert.equal(node('#knob .lightChoice')['aria-pressed'],String(on));
 assert.equal(knob.style['--ambient'],color);
};
lighting(true,undefined); // Pool heating
node('#knob .reset').onclick();
lighting(true,undefined);
press();lighting(true,'#f8fbff');
tap(158,163);turn(-3);lighting(true,'#f8fbff');
press();lighting(true,'#448aff');
node('#knob .skip').onclick();lighting(true,'#448aff');
tap(158,163);turn(-1);press();lighting(false,undefined);
tap(158,163);turn(5);press();lighting(true,'#fa4abd');
press();lighting(true,undefined);
turn(1);press();lighting(true,'#448aff');
press();lighting(true,undefined);

// A candidate belongs to the setup page. Cancellation, timeout and any
// failed check must leave the most recently verified demo profile in place.
node('#knob .reset').onclick();
const network=()=>{turn(-2);press();turn(2);check(/^settings, Network$/);press()};
const change=()=>{turn(1);press();check(/^Change Wi-Fi\?.*Cancel/)};
const field=name=>node('#knob .'+name);
const click=name=>field(name).onclick();
const enter=(name,value)=>{field(name).value=value;field('phone').oninput()};
const begin=()=>{change();turn(1);press();check(/^Scan to join/);assert.equal(field('phone-bay').hidden,false)};
const scan=()=>{click('scan');click('join');click('portal');check(/^Setup code, WAVE4826/)};
function submit(name){
 enter('setup-code','WAVE4826');enter('network-name',name);enter('home-key','sunbeam8');click('connect');
 assert.equal(field('home-key').value,'');
 assert.equal(field('setup-code').value,'');
 check(/^Discovering/);
}
press();tap(81,163);check(/air queued/);
network();check(/^Network, Home.*Back/);
change();tap(120,171);check(/Cancel/);press();check(/^Network, Home/);
change();turn(1);tap(120,171);check(/^Change Wi-Fi\?.*Continue/);
wait(15000);check(/^Master Spa, .*air queued/);

network();begin();tap(120,195);check(/^Network, Home/);
begin();click('manual');check(/^Join Wi-Fi.*WAVE4826/);
enter('temporary-network','Waterline-Demo');enter('join-key','bad');click('join-manual');
assert.match(field('join-error').textContent,/password/);
enter('join-key','WAVE4826');click('join-manual');assert.equal(field('join-key').value,'');
click('portal');wait(15000);check(/^Setup code/);
enter('setup-code','invalid');click('connect');assert.match(field('setup-error').textContent,/code/);
enter('setup-code','WAVE4826');enter('network-name','Garden');enter('home-key','bad');click('connect');
assert.match(field('setup-error').textContent,/password/);
click('phone-back');assert.equal(field('home-key').value,'');
click('portal');enter('home-key','sunbeam8');wait(300000);
check(/^Master Spa, .*air queued/);assert.equal(field('phone-bay').hidden,true);
assert.equal(field('home-key').value,'');
network();begin();scan();submit('Garden');wait(1300);check(/^Discovering, Garden.*Saved network Home/);
click('phone-cancel');wait(4000);check(/^Network, Home/);
begin();scan();submit('Garden');now+=3700; // Cancel is still visible before the next frame.
click('phone-cancel');wait(1000);check(/^Network, Home/);
begin();scan();submit('Garden');wait(15000);check(/^Master Spa, .*air queued/);
network();check(/^Network, Home/);
begin();scan();submit('Garden');wait(4000);check(/^Equipment, 2 controllers.*Saved network Home/);
enter('alias-2','Primary Spa');click('phone-cancel');check(/^Network, Home/);
begin();scan();submit('Garden');wait(4000);assert.equal(field('alias-2').value,'Master Spa');
click('confirm-site');check(/^Wi-Fi saved, Garden.*Saved network Garden/);
click('done');check(/^Network, Garden/);begin();
for(const [name,reason] of [['Terrace','Master Spa offline'],['Studio','Pool offline'],['Guest','Both offline'],['Cabin','Wi-Fi failed']]){
 scan();submit(name);wait(4000);
 check(new RegExp('^Wi-Fi unchanged.*'+reason+'.*Saved network Garden$'));
 click('retry');check(/^Scan to join/);
}
press();check(/^Network, Garden/);
node('#knob .reset').onclick();network();check(/^Network, Home/);
click('reset');
const discover=id=>{field('installation').value=id;click('discover');wait(4000);check(/^Equipment,/)};
discover('home');
assert.equal(field('property-A').textContent,'Pool');
assert.equal(field('property-B').textContent,'Master spa');
assert.equal(field('alias-2').value,'Master Spa');
enter('alias-2','Pool Spa');click('confirm-site');
assert.match(field('name-error').textContent,/different/);
enter('alias-2','Primary Spa');enter('alias-1','');enter('custom-1','Patio');click('confirm-site');
check(/^Primary Spa, Off/);press();check(/Jets start/);turn(1);check(/^Patio, Off/);
press();check(/Jets on/);
discover('pool');wait(300000);assert.equal(field('installation').value,'home');
discover('pool');assert.equal(field('alias-0').value,'Courtyard Pool');
assert.equal(field('custom-0').hidden,true);
click('confirm-site');check(/^Courtyard Pool, Off/);
turn(1);check(/^Settings/);turn(1);check(/^Help/);turn(1);check(/^Courtyard Pool/);
discover('shared');click('confirm-site');check(/^Garden Pool Spa/);turn(1);check(/^Garden Pool/);
turn(1);check(/^Settings/);
discover('spa');enter('alias-0','Rear Spa');click('confirm-site');check(/^Rear Spa/);
press();tap(81,163);check(/air queued/);click('near');check(/Jets on, air on/);
tap(43,88);check(/Jets off$/);assert.equal(field('airButton').disabled,true);
tap(81,163);check(/Jets off$/);
tap(43,88);check(/Jets on$/);assert.equal(field('airButton').disabled,false);
discover('estate');click('confirm-site');check(/^Lap Pool/);
press();turn(1);press();turn(1);check(/^Main Pool, Spa priority/);turn(-2);check(/^Lap Pool, .*89°/);
discover('home');click('confirm-site');check(/^Primary Spa, .*Jets start/);
turn(1);check(/^Patio, .*Jets on/);
click('reset');check(/^Master Spa, Off/);
// Editing already paired dials must never start discovery or replace Wi-Fi.
const discoverImpl=env.DialSession.prototype.discover;
env.DialSession.prototype.discover=()=>{throw new Error('Unexpected discovery during rename')};
const equipment=()=>{turn(-2);press();turn(1);press();check(/^Equipment, .*Rename/)};
press();tap(81,163);equipment();tap(65,158);check(/^Rename, Master Spa/);
assert.equal(field('source-2').textContent,'Filtration / Therapy');
turn(1);check(/^Rename, Primary Spa/);press();check(/^Primary Spa, .*air queued/);
equipment();press();turn(-1);tap(120,187);check(/^Equipment, Primary Spa/);
click('rename');enter('alias-1','Primary Spa');click('confirm-site');check(/different name/);
enter('alias-1','');enter('custom-1','Patio');click('confirm-site');
check(/^Primary Spa, .*air queued/);turn(1);check(/^Patio, Off/);turn(-1);
equipment();press();turn(-1);wait(300000);check(/^Primary Spa, .*air queued/);
network();check(/^Network, Home/);
env.DialSession.prototype.discover=discoverImpl;
// Equipment defaults never retarget a running session. Taps on buttons,
// temperature, editing arrows and Back never fall through to power.
click('reset');press();equipment();
tap(41,65);check(/^Equipment, Pool, Rename, Heat to 89°/);
tap(199,65);check(/^Equipment, Master Spa, Rename, Heat to 104°/);
tap(163,158);check(/^Heat to 104°/);
turn(-80);check(/^Heat to 40°/);turn(70);check(/^Heat to 104°/);
turn(-3);tap(120,192);check(/Equipment, Master Spa, Rename, Heat to 104°/);
tap(163,158);turn(-2);tap(120,109);check(/Equipment, Master Spa, Rename, Heat to 102°/);
tap(120,192);check(/104° at ~.*Jets start at 100°/);
tap(120,88);check(/^Set target 104°/);tap(44,109);check(/^Set target 103°/);
tap(120,155);check(/103° at ~.*Jets start at 99°/);
tap(120,193);check(/^Master Spa, Off$/);
tap(120,100);check(/102° at ~.*Jets start at 98°/);press();
turn(-1);press();turn(6);check(/Starts at 102°/);press();check(/^Master Spa, Off$/);
discover('spa');click('confirm-site');press();check(/104° at ~.*Jets start at 100°/);press();
discover('home');click('confirm-site');press();check(/102° at ~.*Jets start at 98°/);press();
assert.deepEqual(JSON.parse(storage.get('waterline.demo.defaults.1.home')),[89,104,102]);
equipment();tap(163,158);turn(-5);wait(15000);check(/^Master Spa, Off$/);
press();check(/102° at ~/);press();
wall=new Date(2026,4,1,22,41).getTime();
click('reset');click('cold');press();check(/104° at ~11:15 pm.*Jets start at 100°/);
click('linkTest');check(/Last reading.*Cancel jets/);
press();check(/Last reading/);
click('advance');check(/Updating/);
click('advance');check(/Reconnecting/);
click('advance');check(/Connection lost.*Cancel jets/);
click('linkTest');check(/Jets start at 100°/);
click('linkTest');tap(120,187);check(/Last reading, 0s ago$/);
click('linkTest');check(/Jets off/);
click('skip');check(/101°, Near target \(104°\), Jets off/);
click('reset');press();click('linkTest');
for(let n=0;n<5;n++)click('advance');
click('linkTest');check(/Jets off/);
wall=new Date(2026,4,1,23,57).getTime();
click('reset');tap(120,100);check(/104° at ~12:19 am/);
turn(-2);press();turn(5);press();check(/^About/);
now+=15000;tap(120,192);check(/^Master Spa, .*Jets start at 100°/);
turn(2);tap(120,101);check(/^Pool, .*89° at ~/);
assert(labels.some(([s,x,y])=>s==='pool heat'&&y===209));
console.log('Discovery, confirmation, naming, dial input, menus, phone setup, Wi-Fi fallback, Help, log alignment, lighting and idle checks passed.');
