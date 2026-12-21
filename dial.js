// Rendering and input adapter. Live mode is a one-way view of the monitor.
const dial=(()=>{
 const q=s=>document.querySelector('#knob '+s);
 const canvas=q('canvas'), ctx=canvas.getContext('2d');
 let started=false, sim=new DialSession(), selected=1, live=false, edit=null, panels=[], speed=1, last=Date.now(), moving=null, tick=0;
 const names=sim.names, reduced=matchMedia('(prefers-reduced-motion: reduce)');
 const duration=m=>Math.floor(m/60)+':'+String(Math.floor(m%60)).padStart(2,'0');
 const fmt=v=>v==null?'—':Math.floor(v+1e-7)+'°';
 function read(i){
  if(!live)return {...sim.bodies[i],phase:sim.phase(i),eta:null};
  const p=panels.find(a=>a.therapy===(i===2));
  const modes=p?byKind(p,'BODY'):[];
  const o=i===2?modes.find(b=>b.STATUS==='ON')||modes.find(b=>b.sub==='SPA'):modes.find(b=>b.sub===(i?'SPA':'POOL'));
  const online=p?.online&&o&&Date.now()/1000-p.updated<95;
  const valid=online&&o.STATUS==='ON';
  const sample=valid?observed(p,o):null;
  const temp=sample?.current?sample.value:null;
  const target=online&&num(o.LOTMP)!=='—'?+o.LOTMP:null;
  const requested=['1','4'].includes(o?.HTMODE);
  const enabled=o?.MODE!=='1'&&o?.HTSRC&&o.HTSRC!=='00000';
  const phase=!online?'offline':!valid?'off':temp==null?'unknown':requested&&temp<target?'warming':
   enabled&&target!=null&&temp>=target?'ready':'off';
  return {name:names[i],temp,target,phase,eta:valid?p.forecast?.[o.id]?.eta:null,unit:p?unit(p):'F',mode:i===2&&valid?title(o):'',active:valid};
 }
 const status=(b,i)=>({ready:'Holding '+fmt(b.target),warming:live?'Heat requested':'Heating',off:live&&!b.active?'Inactive':'Heat off',paused:'Spa priority',offline:'Offline',unknown:'No reading'})[b.phase];
 const timeText=m=>{const n=Math.max(1,Math.ceil(m-1e-6));return(n>=60?Math.floor(n/60)+'h':'')+(n%60?n%60+'m':'')};
 function message(b){
  if(edit!==null)return 'Rotate to set';
  if(b.phase!=='warming')return status(b,selected);
  const mins=live?(b.eta-Date.now()/1000)/60:(b.target-b.temp)/b.rate;
  return fmt(b.target)+(mins>0?' in '+timeText(mins):' · Estimating');
 }
 let book=null,raw=[],historyError=false;
 const dateKey=t=>new Date(t*60000).toLocaleDateString('en-US',{month:'short',day:'numeric'});
 const hhmm=t=>new Date(t*60000).toLocaleTimeString('en-GB',{hour:'2-digit',minute:'2-digit',hour12:false});
 function groupDays(){
  const i=selected,p=panels.find(o=>o.therapy===(i===2));
  const values=live?raw.filter(r=>r[1]===p?.host).map(r=>[r[0]/60,r[4],i===2?r[9]??r[6]:i?r[9]:r[6]]):
   sim.samples.map(r=>[r[0],r[1],r[2+i]]);
  const days=new Map();
  for(const row of values){
   const key=dateKey(row[0]);
   if(!days.has(key))days.set(key,[]);
   days.get(key).push(row);
  }
  const items=[...days.entries()];
  const index=items.findIndex(([k])=>k===book?.key);
  const d=index<0?Math.max(0,items.length-1):index;
  const [key,rows]=items[d]||['Today',[]];
  const cursor=book?.list&&book.cursor>=0?Math.min(book.cursor,rows.length-1):rows.length-1;
  book={days:items,d,key,rows,list:book?.list||false,cursor};
 }
 async function loadDays(){
  if(!live||!book)return;
  try{
   const r=await fetch('/api/history',{signal:AbortSignal.timeout(8000)});
   if(!r.ok)throw Error();
   raw=await r.json();historyError=false;
  }catch{historyError=true}
  if(book&&live){groupDays();update()}
 }
 function browse(){
  if(book)book=null;
  else{edit=null;groupDays();loadDays()}
  update();
 }
 function browseTurn(n){
  if(book.list){
   book.cursor=Math.min(book.rows.length-1,Math.max(0,book.cursor+n));
  }else if(book.days.length){
   book.d=Math.min(book.days.length-1,Math.max(0,book.d+n));
   [book.key,book.rows]=book.days[book.d];book.cursor=book.rows.length-1;
  }
 }
 function drawBook(g,print){
  const {rows,key,cursor,list,d,days}=book;
  print(names[selected].toUpperCase(),40,12,'#c8d8ea',650,110);
  print((!list&&d>0?'‹  ':'')+key+(!list&&d<days.length-1?'  ›':''),60,16);
  if(!rows.length)print(historyError?'Log unavailable':'No samples',116,16);
  else if(list){
   print('Time     Water     Air',82,12,'#bad0e6');
   for(let j=-2;j<=2;j++){
    const r=rows[cursor+j];if(!r)continue;
    const y=130+17*j;
    if(j===0){g.fillStyle='#164776';g.beginPath();g.roundRect(38,y-9,164,18,8);g.fill()}
    g.textAlign='center';g.font='600 13px Segoe UI';
    [hhmm(r[0]),fmt(r[2]),fmt(r[1])].forEach((v,k)=>{
     g.fillStyle=['#f2f7ff','#72dcff','#ffc878'][k];g.fillText(v,[66,126,174][k],y);
    });
   }
  }else{
   const vals=rows.flatMap(r=>r.slice(1)).filter(Number.isFinite);
   const lo=Math.min(...vals,110)-1,hi=Math.max(...vals,45)+1;
   const first=rows[0][0],end=rows.at(-1)[0];
   for(const y of [83,110,137]){g.fillStyle='#26405c';g.fillRect(40,y,160,1)}
   for(const k of [1,2]){
    g.strokeStyle=g.fillStyle=k===2?'#72dcff':'#ffc878';
    g.lineWidth=2;g.beginPath();let prev=null,point=null;
    for(const r of rows){
     if(r[k]==null){prev=null;continue}
     const x=40+160*(r[0]-first)/Math.max(1,end-first),y=137-54*(r[k]-lo)/(hi-lo);
     if(prev&&r[0]-prev<=1)g.lineTo(x,y);else{g.moveTo(x,y);g.lineTo(x+1,y)}
     prev=r[0];point=[x,y];
    }
    g.stroke();
    if(point){g.beginPath();g.arc(...point,3,0,2*Math.PI);g.fill()}
    g.font='600 12px Segoe UI';g.textAlign='center';
    g.fillText((k===2?'Water ':'Air ')+fmt(rows.at(-1)[k]),k===2?82:158,164);
   }
   print(hhmm(first)+'                  '+hhmm(end),148,11,'#a6bed6',500,162);
  }
  print(list?'Tap for graph':'Tap for list',186,13,'#b4ddff',600,130);
  print('Back',205,12,'#f3f9ff',600,80);
 }
 let menu=null,toast='',until=0,resetCount=0;
 const palette={
  Blue:['#448aff'], Green:['#24d880'], Red:['#ff4545'], White:['#f8fbff'], Magenta:['#fa4abd'],
  SAm:['#f4f9ff','#eb45be','#388aff','#26d484'], Party:['#f14f50','#ffcc45','#45edbf','#6c78ff'],
  Romance:['#f28dcb','#aa7eea','#8ab6ff'], Caribbean:['#36e7b3','#2593ff'],
  American:['#ff4349','#fffaff','#397cff'], 'California Sunset':['#ff9a40','#f54b3b','#da4ed2'],
  Royal:['#3393fc','#13cb84','#cb45ef']
 };
 function menuPage(page='main'){
  book=null;edit=null;toast='';
  const items=page==='colors'?['Back','Restore',...Object.keys(palette)]:
    live?['Back','Daily log']:['Back','Light color','Daily log'];
  menu={page,items,pos:0};
 }
 function previewColor(){
  const b=sim.bodies[selected];
  if(menu?.page!=='colors'||!menu.pos)return b.light;
  return menu.pos===1?b.originalLight:menu.items[menu.pos];
 }
 function drawMenu(g,print){
  const {items,pos,page}=menu;
  const light=page==='colors';
  print(light?'LIGHT COLOR':names[selected].toUpperCase(),48,13,'#aacee7',700,112);
  const first=Math.max(0,Math.min(items.length-3,pos-1));
  for(let j=0;j<3;j++){
   const n=first+j,label=items[n];if(!label)continue;
   const y=85+36*j,active=n===pos;
   if(active){
    g.fillStyle='#155789';g.beginPath();g.roundRect(36,y-16,168,32,16);g.fill();
   }
   if(light&&n>=2){
    const colors=palette[label],band=g.createLinearGradient(51,0,65,0);
    colors.forEach((c,i)=>band.addColorStop(i/Math.max(1,colors.length-1),c));
    g.fillStyle=band;g.beginPath();g.arc(58,y,6,0,2*Math.PI);g.fill();
   }
   print(label,y,active?17:15,active?'#fcfeff':'#a4bed6',active?650:500,light?104:134);
  }
  const note=light?(pos===1?'Restore '+sim.bodies[selected].originalLight:(pos===0?'Return':pos===items.indexOf(sim.bodies[selected].light)?'Selected':'Push to apply')):
   !live&&pos===1?sim.bodies[selected].light:'Push to select';
  print(note,190,12,'#9ed4ed',600,110);
 }
 function selectMenu(){
  const choice=menu.items[menu.pos];
  if(choice==='Back'){
   if(menu.page==='colors')menuPage();
   else menu=null;
  }else if(choice==='Daily log'){
   menu=null;browse();return;
  }else if(!live&&choice==='Light color'){
   menuPage('colors');
  }else if(!live&&menu.page==='colors'){
   sim.setColor(selected,choice==='Restore'?null:choice);
   flash(sim.bodies[selected].light+' light');
   menu=null;
  }
  update();
 }
 function flash(text){toast=text;until=performance.now()+2200}
 function checkReset(){
  if(sim.resets===resetCount)return;
  resetCount=sim.resets;
  if(live)return;
  menu=book=edit=null;
  flash('3 AM · Reset');
 }
 function jets(g,now,b){
  for(const side of [-1,1]){
   g.save();g.translate(120,101);g.scale(side,1);g.lineCap='round';
   if(b.jets)for(let k=-2;k<=2;k++){
    const f=(now/790+(k+2)*0.23)%1;
    const x=94-28*f,y=k*(1.9+1.15*f)+Math.sin(6*f+k)*0.55;
    g.strokeStyle='rgba(89,198,255,'+(1-f*.72)+')';g.lineWidth=1.4;
    g.beginPath();g.moveTo(95,k*1.9);g.quadraticCurveTo(86,k*2,x,y);g.stroke();
    g.fillStyle='rgba(172,239,255,'+(1-f*.64)+')';
    g.beginPath();g.arc(x-2,y,1.65,0,Math.PI*2);g.fill();
   }
   if(b.blower)for(let k=0;k<6;k++){
    const f=(now/(1250+101*k)+k*0.163+(side+1)*0.063)%1;
    const x=94-26*(1-(1-f)**1.6)+Math.sin(5*f+k*2)*1.6;
    const y=(k%3-1)*4-1-(17+3*(k%4))*f*f;
    g.strokeStyle='rgba(182,242,255,'+Math.min(0.95,6*f,4*(1-f))+')';
    g.lineWidth=1.15;
    g.beginPath();g.arc(x,y,1.5+(k%3)*0.6+f,0,Math.PI*2);g.stroke();
   }
   g.restore();
  }
 }
 function jetText(b){
  return b.jets?'Jets on':b.jetsOff?'Jets off':'Jets start at '+fmt(b.jetStart);
 }
 function drawJetHint(g,b){
  const lines=b.jetsOff?['Jets','off']:['Jets','start at',fmt(b.jetStart)];
  g.save();
  g.textAlign='center';g.textBaseline='middle';
  lines.forEach((s,k)=>{
   const last=k===lines.length-1;
   g.font=last?'700 15px Segoe UI':'600 12px Segoe UI';
   g.fillStyle=last?'#a7edff':'#b9d7ed';
   g.fillText(s,48,98+(k-(lines.length-1)/2)*15,45);
  });
  g.restore();
 }
 function draw(now){
  const i=selected,b=read(i),g=ctx;
  g.clearRect(0,0,240,240);
  g.fillStyle='#061322';g.fillRect(0,0,240,240);
  const spun=!menu&&!book&&b.phase==='warming';
  const angle=spun&&!reduced.matches?now/1200:0;
  const band=g.createConicGradient(angle,120,120);
  const preview=menu?.page==='colors'?palette[previewColor()]:null;
  const stops=preview?[...preview,preview[0]]:menu?['#579cda','#71dfeb','#579cda']:spun?['#ff4f50','#ff5248','#318bff','#35baff','#ff4f50']:!book&&b.phase==='ready'?['#ff5845','#ff8470','#fa393f','#ff5845']:['#438fff','#42caff','#2674f1','#438fff'];
  stops.forEach((c,j)=>band.addColorStop(j/(stops.length-1),c));
  const arc=(r,w,color,start=0,end=2*Math.PI)=>{
   g.beginPath();g.arc(120,120,r,start,end);g.lineWidth=w;g.strokeStyle=color;g.stroke();
  };
  // Canvas angles start at three o'clock, CSS conic gradients at twelve.
  knob.style.setProperty('--ambient','conic-gradient(from '+(angle+Math.PI/2)+'rad,'+stops.join(',')+')');
  arc(113,10,band);
  for(let j=0;j<60;j++)arc(102,j%5?2:5,j%5?'#2a4259':'#647e94',j*Math.PI/30,j*Math.PI/30+0.013);
  function print(str,y,size,color='#f4fbff',weight=600,max=180){
   g.textAlign='center';g.textBaseline='middle';g.font=weight+' '+size+'px "Segoe UI",sans-serif';g.fillStyle=color;g.fillText(str,120,y,max);
  }
  if(menu)return drawMenu(g,print);
  if(book)return drawBook(g,print);
  function button(cx,w,label,fill,y=179,ink='#f5faff'){
   const inset=fill?0:1;
   g.beginPath();g.roundRect(cx-w/2+inset,y-17+inset,w-2*inset,34-2*inset,17-inset);
   if(fill){g.fillStyle=fill;g.fill()}
   else{g.strokeStyle=ink;g.lineWidth=2;g.stroke()}
   g.textAlign='center';g.textBaseline='middle';g.font='650 14px Segoe UI';g.fillStyle=ink;
   g.fillText(label,cx,y,w-12);
  }
  print(toast&&now<until?toast:b.name.toUpperCase(),48,15,'#cbe0f2',700,119);
  const hint=!live&&i&&b.on&&!b.jets&&edit===null;
  if(hint)drawJetHint(g,b);
  if(b.jets&&edit===null)jets(g,reduced.matches?315:now,b);
  g.save();
  if(hint)g.translate(16,0);
  print(fmt(edit??b.temp),97,56,'#f6fbff',650,hint?116:125);
  g.restore();
  print(message(b),141,16,b.phase==='ready'?'#ffafa0':'#a8deff',600,174);
  if(edit!==null){
   print('−                           +',97,26,'#80d5ff',600,173);
   button(80,76,'Cancel','#22374d');button(160,72,'Save','#125c97');
  }else if(live){
   print(b.mode||'Live view',179,14,'#8ec8ef',600,130);
  }else if(i&&b.on){
   button(82,74,'Air',b.blower?'#60dfd2':null,173,b.blower?'#053035':'#60dfd2');
   if(b.airRequested&&!b.jets){
    // Outline stays hollow until air actually runs. A small clock means queued.
    g.strokeStyle='#60dfd2';g.lineWidth=1.5;
    g.beginPath();g.arc(60,173,6,0,2*Math.PI);g.stroke();
    g.beginPath();g.moveTo(60,169);g.lineTo(60,173);g.lineTo(63,175);g.stroke();
   }
   button(159,70,'Stop','#883748',173);
   print(duration(Math.ceil(b.end-sim.now))+' left',202,12,'#b6cee5');
  }else{
   const action=b.phase==='paused'?'View spa':b.on?'Stop heat':i?'Start spa':'Heat pool';
   button(120,114,action,b.on?'#883748':'#144a7e');
  }
 }
 function update(){
  checkReset();
  const i=selected,b=read(i);
  q('.browse').hidden=!book;
  q('.lightChoice').hidden=live;
  const color=previewColor(),swatches=palette[color];
  q('.lightChoice i').style.background=swatches.length===1?swatches[0]:'linear-gradient(120deg,'+swatches.join(',')+')';
  q('.lightChoice span').textContent=(menu?.page==='colors'&&menu.pos?'Preview · ':'Light · ')+color;
  q('.readout').hidden=!!menu;
  q('.dial-actions').hidden=!!menu&&menu.page!=='colors';
  q('.logMode').hidden=!book;
  q('.logMode').textContent=book?.list?'Graph':'List';
  q('.airButton').hidden=!!menu||live||!i||!b.on||!!book||edit!==null;
  const queued=b.airRequested&&!b.jets;
  q('.airButton').setAttribute('aria-pressed',String(!!b.airRequested));
  q('.airButton').dataset.queued=String(!!queued);
  q('.airButton').title=queued?'Air queued for jets. Tap to cancel.':'Toggle air';
  q('.near').hidden=live||!i;
  q('.near').disabled=edit!==null||!b.on||b.jets||b.jetsOff||(b.jetStart-b.temp)/b.rate>=b.end-sim.now;
  q('.clock').textContent=live?'Read only':'Demo · '+hhmm(sim.startMinute+sim.now)+'  (+'+duration(sim.now)+')';
  q('.pager').querySelectorAll('button').forEach((el,k)=>{
   el.setAttribute('aria-pressed',String(i===k));
   const v=read(k);
   el.querySelector('small').textContent=fmt(v.temp)+' · '+status(v,k);
   el.dataset.phase=v.phase;
  });
  q('.mode').querySelectorAll('button').forEach((el,k)=>el.setAttribute('aria-pressed',String(!!k===live)));
  q('.demo-tools').hidden=live||!!book||!!menu;
  q('.isolation').textContent=live?'Live readings · Controls disabled':'Simulation only · No equipment commands';
  q('.targetEdit').hidden=live||!!book;
  q('.targetEdit').disabled=b.phase==='paused';
  q('.targetEdit').textContent=edit!==null?'Cancel edit':'Adjust target';
  q('.push').textContent=menu?'Select':'Push';
  q('.timeLeft').textContent=live?'Panel target':i?'Auto-off':'Pool timer';
  q('.remaining').textContent=live?fmt(b.target):b.end!=null?duration(Math.ceil(b.end-sim.now))+' left':i?'2 h from start':'No timer';
  q('.jetLabel').textContent=live?'Forecast':i?'Jets':'Heat control';
  q('.jets').textContent=live?(b.eta?shortClock(b.eta):status(b,i)):i?(!b.on||b.jetsOff?'Off':b.jets?'On':'At '+fmt(b.jetStart))+(queued?' · Air queued':''):(b.phase==='paused'?'Spa priority':b.on?'Enabled':'Off');
  q('.routing').textContent=menu?(menu.page==='colors'?'Rotate to preview a color or show. Push to apply it until 3 AM. Restore returns to '+b.originalLight+'.':'Rotate the rim to highlight an item. Push to select. Back returns to the dial.'):book?(live?'Air and active water readings from the dashboard.':'Example days plus this simulated session. Rotate by day in the graph or by minute in the list.'):live?'Panel data only. Switch to Demo to try the controls.':
    i===2?'The Master spa has a separate heater.':sim.bodies[1].on?'Pool Spa has priority. Stopping it restores the pool’s previous heat setting.':'The pool and Pool Spa share a heater. Starting this spa pauses pool heat.';
  q('.instructions').textContent=menu?'Rotate to choose. Push to select.':
   book?(book.list?'Rotate by minute. Tap for the graph or push for the menu.':'Rotate by day. Tap for the list or push for the menu.'):
   edit!==null?'Rotate to set a temperature. Tap Save or Cancel.':
   live?'Rotate to switch bodies. Push for the menu. Live readings only.':
   i&&b.on?(b.jets?'Tap the spray to stop jets.':'Tap the jet text to start jets now.')+(queued?' Air will start with the jets.':' Push for the menu.'):
   'Rotate to switch bodies. Tap the screen to start or stop. Push for the menu.';
  q('.skip').disabled=edit!==null||sim.phase(i)!=='warming'||(b.end!=null&&(b.target-b.temp)/b.rate>=b.end-sim.now);
  q('.expire').disabled=edit!==null||!b.end;
  const log=q('.events');
  log.hidden=live;
  log.replaceChildren(...sim.events.slice(0,3).map(e=>{
   const li=document.createElement('li'),t=document.createElement('time');
   t.textContent='+'+duration(e.minute);li.append(t,e.text);return li;
  }));
  canvas.setAttribute('aria-label',menu?(menu.page==='colors'?'Light color':'Menu')+', '+menu.items[menu.pos]:book?b.name+' '+book.key+' '+(book.list?'list '+(book.rows[book.cursor]?hhmm(book.rows[book.cursor][0]):''):'graph'):b.name+', '+fmt(edit??b.temp)+', '+message(b)+(!live&&i&&b.on&&edit===null?', '+jetText(b)+(b.blower?', air on':queued?', air queued':''):''));
  draw(performance.now());
 }
 function step(){
  const now=Date.now();
  if(!started){started=true;last=now}
  const wasOn=sim.bodies[selected].on;
  sim.advance(Math.max(0,now-last)*speed/60000);last=now;
  checkReset();
  if(wasOn&&!sim.bodies[selected].on)edit=null;
 }
 function select(i){step();selected=i;edit=null;menu=null;toast='';if(book){book=null;groupDays()}update()}
 function turn(n){
  step();
  if(menu)menu.pos=((menu.pos+n)%menu.items.length+menu.items.length)%menu.items.length;
  else if(book)browseTurn(n);
  else if(edit!==null)edit=Math.min(104,Math.max(40,edit+n));
  else selected=((selected+n)%3+3)%3;
  tick+=n*15;
  q('.rim').style.transform='rotate('+tick+'deg)';
  update();
 }
 function push(){
  step();
  if(menu)return selectMenu();
  menuPage();update();
 }
 function toggleLog(){if(book){book.list=!book.list;update()}}
 function screenAction(){
  if(live||menu||book)return;
  const wasOn=sim.bodies[selected].on;
  step();
  if(wasOn&&!sim.bodies[selected].on)return update();
  if(edit!==null){sim.adjust(selected,edit);edit=null}
  else if(sim.paused(selected))selected=1;
  else sim.toggle(selected);
  update();
 }
 function changeTarget(){
  if(menu||book||live||sim.paused(selected))return;
  edit=edit===null?sim.bodies[selected].target:null;update();
 }
 function toggleJets(){if(menu||live||book||edit!==null)return;step();sim.toggleJets(selected);update()}
 function blower(){if(menu||live||book||edit!==null)return;step();sim.blow(selected);update()}
 q('.browse').onclick=browse;q('.airButton').onclick=blower;q('.logMode').onclick=toggleLog;
 q('.three').onclick=()=>{step();sim.advance(sim.nextReset-sim.now);update()};
 q('.near').onclick=()=>{step();const b=sim.bodies[selected];if(b.on&&!b.jets&&!b.jetsOff)sim.advance(Math.min((b.jetStart-b.temp)/b.rate,b.end-sim.now));update()};
 q('.pager').querySelectorAll('button').forEach((el,k)=>el.onclick=()=>select(k));
 q('.mode').querySelectorAll('button').forEach((el,k)=>el.onclick=()=>{step();live=!!k;edit=null;menu=null;book=null;toast='';update()});
 q('.left').onclick=()=>turn(-1);q('.right').onclick=()=>turn(1);
 q('.push').onclick=push;q('.targetEdit').onclick=changeTarget;
 q('.speed').onchange=e=>{step();speed=+e.target.value;update()};
 q('.reset').onclick=()=>{sim=new DialSession();resetCount=0;last=Date.now();speed=1;q('.speed').value='1';select(1)};
 q('.skip').onclick=()=>{step();const b=sim.bodies[selected];if(sim.phase(selected)==='warming')sim.advance(Math.min((b.target-b.temp)/b.rate,b.end==null?Infinity:b.end-sim.now));update()};
 q('.expire').onclick=()=>{step();sim.advance(sim.bodies[selected].end-sim.now);edit=null;update()};
 const knob=q('.device');
 knob.addEventListener('wheel',e=>{e.preventDefault();if(e.deltaY)turn(Math.sign(e.deltaY))},{passive:false});
 knob.onkeydown=e=>{
  if(['ArrowLeft','ArrowRight','ArrowUp','ArrowDown','Enter',' ','Escape','t','T','l','L','j','J'].includes(e.key)){
   e.preventDefault();
   if(e.key.startsWith('Arrow'))turn(['ArrowRight','ArrowUp'].includes(e.key)?1:-1);
   else if(e.key==='Escape'){if(menu?.page==='colors')menuPage();else menu=null;edit=null;book=null;update()}
   else if(e.key.toLowerCase()==='l'&&!e.repeat&&!menu)browse();
   else if(e.key.toLowerCase()==='j'&&!e.repeat)toggleJets();
   else if(e.key.toLowerCase()==='t')changeTarget();
   else if(!e.repeat&&['Enter',' '].includes(e.key))push();
  }
 };
 function coords(e){
  const rect=canvas.getBoundingClientRect();
  const x=e.clientX-rect.left-120,y=e.clientY-rect.top-120;
  return {x,y,angle:Math.atan2(y,x),rim:Math.hypot(x,y)>120};
 }
 knob.onpointerdown=e=>{
  if(moving||e.button!==0)return;
  knob.focus({preventScroll:true});knob.setPointerCapture(e.pointerId);
  moving={...coords(e),id:e.pointerId,start:Date.now(),delta:0,turned:false};
 };
 knob.onpointermove=e=>{
  if(!moving?.rim||moving.id!==e.pointerId)return;
  const a=coords(e).angle,d=a-moving.angle;
  moving.delta+=Math.atan2(Math.sin(d),Math.cos(d));moving.angle=a;
  const n=Math.trunc(moving.delta/(Math.PI/8));
  if(n){moving.delta-=n*Math.PI/8;moving.turned=true;turn(n)}
 };
 knob.onpointercancel=()=>moving=null;
 knob.onpointerup=e=>{
  if(moving?.id!==e.pointerId)return;
  const m=moving,{x,y}=coords(e);moving=null;
  if(m.turned)return;
  if(!m.rim&&Math.abs(x-m.x)>34)return turn(x<m.x?1:-1);
  if(m.rim){if(Math.hypot(x-m.x,y-m.y)<9)push();return}
  if(menu)return;
  if(book)return y>76||y< -80?browse():toggleLog();
  if(edit!==null){
   if(y>34&&x<0)return changeTarget();
   if(Math.abs(x)>52&&y<10)return turn(x>0?1:-1);
   if(y>34&&x>=0)return screenAction();
   return;
  }
  if(live)return;
  const active=sim.bodies[selected].on;
  if(y< -54)return;
  if(selected&&active&&y>=-51&&y<=6){
   const running=sim.bodies[selected].jets;
   if(x>=-104&&x<=(running?-60:-47)||running&&x>=60&&x<=104)return toggleJets();
  }
  if(y<36&&active&&!sim.paused(selected))return changeTarget();
  if(selected&&active){
   if(y<34||y>72)return;
   if(x>=-78&&x<=-1)return blower();
   if(x<3||x>77)return;
  }else if(y<39||y>80||Math.abs(x)>61)return;
  screenAction();
 };
 function frame(t){
  if(!qRoot.hidden&&!document.hidden){
   if(t-nextUpdate>=500){const minute=Math.floor(sim.now);step();if(book&&!live&&Math.floor(sim.now)!==minute)groupDays();update();nextUpdate=t}
   else if(t-lastFrame>40&&!menu&&!book&&!reduced.matches&&(read(selected).phase==='warming'||read(selected).jets||read(selected).blower))draw(t);
   else return requestAnimationFrame(frame);
   lastFrame=t;
  }
  requestAnimationFrame(frame);
 }
 const qRoot=document.querySelector('#knob');
 let nextUpdate=0,lastFrame=0;
 requestAnimationFrame(frame);
 return {sync(data){panels=data;step();if(book){if(live)loadDays();else groupDays()}update()}};
})();
