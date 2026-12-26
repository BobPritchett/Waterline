// Rendering and input adapter. Live mode is a one-way view of the monitor.
// https://youtu.be/cwrHpvNtZOs • node-qrcode 1.5.4, level M. Include a four-module quiet zone.
const trainingQr=[
 '11111110010111001001001111111',
 '10000010101000111011001000001',
 '10111010000011101010101011101',
 '10111010011011110111101011101',
 '10111010110010100111001011101',
 '10000010010011000011001000001',
 '11111110101010101010101111111',
 '00000000000111101101000000000',
 '10101010001010110101100010010',
 '11011000011000110111101001001',
 '10000111101001000000111010111',
 '11010001001000010100000000010',
 '10111110101100001000001101011',
 '01111000111001011010111001001',
 '11111111101010111110010111011',
 '00111000101011101100111001010',
 '00001111011010110000011101011',
 '01011101111110110000111001101',
 '10110110111101000100001100011',
 '01011000011000010110011011010',
 '10101111001110001100111110000',
 '00000000101111011111100010111',
 '11111110010000111111101011011',
 '10000010010011101110100011010',
 '10111010110110110010111110010',
 '10111010000010110000100110100',
 '10111010101100100101000111001',
 '10000010011011010001100000010',
 '11111110111001101000111001011',
];
const dial=(()=>{
 const q=s=>document.querySelector('#knob '+s);
 const canvas=q('canvas'), ctx=canvas.getContext('2d');
 ctx.scale(canvas.width/240,canvas.height/240);
 const defaultsKey=id=>'waterline.demo.defaults.1.'+id;
 function newSite(id='home'){
  const site=new DialSession(Date.now(),[],id);
  try{
   const values=JSON.parse(localStorage.getItem(defaultsKey(id)));
   if(Array.isArray(values)&&values.length===site.bodies.length)values.forEach((v,i)=>site.setDefault(i,v));
  }catch{} // Browser storage may be unavailable on file URLs.
  return site;
 }
 let sim=newSite(), selected=2, live=false, edit=null, panels=[], speed=1, last=Date.now(), moving=null, tick=0;
 const reduced=matchMedia('(prefers-reduced-motion: reduce)');
 const fmt=v=>v==null?'—':Math.floor(v+1e-7)+'°';
 function read(i){
  if(!live){
   const link=sim.connection(i);
   if(link)return {...sim.loss(i).readings[i],link};
   const phase=sim.phase(i);
   return {...sim.bodies[i],phase,forecast:phase==='warming'?sim.forecast(i):null};
  }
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
  return {name:['Pool','Pool Spa','Master Spa'][i],temp,target,phase,eta:valid?p.forecast?.[o.id]?.eta:null,unit:p?unit(p):'F',mode:i===2&&valid?title(o):'',active:valid};
 }
 const status=b=>({ready:'Holding '+fmt(b.target),warming:live?'Heat requested':'Heating',off:live&&!b.active?'Inactive':'Off',paused:'Spa priority',offline:'Offline',unknown:'No reading'})[b.phase];
 function timeText(mins){
  const end=live?new Date(Date.now()+mins*60000):
   new Date((sim.startMinute+Math.ceil(sim.now+mins-1e-6))*60000);
  const h=end.getHours();
  return (h%12||12)+':'+String(end.getMinutes()).padStart(2,'0')+(h<12?' am':' pm');
 }
 function message(b){
  if(edit!==null)return 'Rotate to set';
  if(b.phase!=='warming')return status(b);
  const mins=live?(b.eta-Date.now()/1000)/60:b.forecast.minutes;
  if(!live&&b.temp>=b.forecast.goal)return 'Near target ('+fmt(b.target)+')';
  return mins>0?fmt(b.target)+' at ~'+timeText(mins):'Heating to '+fmt(b.target);
 }
 let book=null,raw=[],historyError=false;
 const dayLabel=new Intl.DateTimeFormat('en-US',{month:'short',day:'numeric'});
 const clockLabel=new Intl.DateTimeFormat('en-GB',{hour:'2-digit',minute:'2-digit',hour12:false});
 const hhmm=t=>clockLabel.format(t*60000);
 function groupDays(){
  const i=selected,samples=live?raw:sim.samples;
  // Demo samples append until history is trimmed or replaced. Live snapshots
  // can revise an earlier minute, so rebuild them when fresh data arrives.
  const append=!live&&book?.samples===samples&&book.i===i&&book.first===samples[0];
  if(append&&book.count===samples.length)return;
  const items=append?book.days:[];
  let midnight=append?book.midnight:-Infinity;
  const host=live?panels.find(o=>o.therapy===(i===2))?.host:null;
  for(let j=append?book.count:0;j<samples.length;j++){
   const r=samples[j];
   if(live&&r[1]!==host)continue;
   const minute=live?r[0]/60:r[0];
   if(minute>=midnight){
    const date=new Date(minute*60000);
    items.push([dayLabel.format(date),[]]);
    midnight=date.setHours(24,0,0,0)/60000;
   }
   items.at(-1)[1].push(live?[minute,r[4],i===2?r[9]??r[6]:i?r[9]:r[6]]:[minute,r[1],r[2+i]]);
  }
  const index=items.findIndex(([k])=>k===book?.key);
  const d=index<0?Math.max(0,items.length-1):index;
  const [key,rows]=items[d]||['Today',[]];
  const cursor=book?.list&&book.cursor>=0?Math.min(book.cursor,rows.length-1):rows.length-1;
  book={days:items,d,key,rows,list:book?.list||false,cursor,i,samples,count:samples.length,first:samples[0],midnight};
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
  print(read(selected).name.toUpperCase(),40,12,'#c8d8ea',650,110);
  print(key,60,16);
  if(!list)arrows(g,60,42,16,d>0,d<days.length-1);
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
 let menu=null;
 const palette={
  Blue:['#448aff'], Green:['#24d880'], Red:['#ff4545'], White:['#f8fbff'], Magenta:['#fa4abd'],
  SAm:['#f4f9ff','#eb45be','#388aff','#26d484'], Party:['#f14f50','#ffcc45','#45edbf','#6c78ff'],
  Romance:['#f28dcb','#aa7eea','#8ab6ff'], Caribbean:['#36e7b3','#2593ff'],
  American:['#ff4349','#fffaff','#397cff'], 'California Sunset':['#ff9a40','#f54b3b','#da4ed2'],
  Royal:['#3393fc','#13cb84','#cb45ef']
 };
 const colors=['Off',...Object.keys(palette),'Restore'];
 const settingsItems=['Daily log','Equipment','Network','Brightness','Demo speed','About','Back'];
 const aboutLines=['Waterline','Browser simulator','Designed by Bob Pritchett','BobPritchett.com'];
 const credits=['Waterline · MIT','© 2026 Bob Pritchett','Third-party notices','github.com/','BobPritchett/','Waterline','See THIRD_PARTY_','NOTICES.md'];
 const heatOptions=Array.from({length:65},(_,j)=>40+j);
 function settings(row){
  const items=live?['Daily log','About','Back']:settingsItems;
  openPage('settings',items,Math.max(0,items.indexOf(row)));
 }

 let utility=null,brightness=100,idleSince=performance.now(),dim=false;
 const inPage=()=>!!(menu||book||edit!==null);
 const view=()=>utility??selected;
 const wrap=(n,len)=>(n%len+len)%len;
 function home(){book=menu=edit=null;utility=null}
 function openPage(page,items=[],pos=0){menu={page,items,pos};edit=book=null;utility=null}
 function lightMenu(){
  if(live||utility||inPage()||sim.loss(selected))return;
  openPage('colors',colors,Math.max(0,colors.indexOf(sim.bodies[selected].light)));
 }
 function previewColor(){
  if(live)return 'Off';
  const b=sim.bodies[selected];
  if(menu?.page!=='colors')return b.light;
  const choice=colors[menu.pos];
  return choice==='Restore'?b.originalLight:choice;
 }
 // The center label never shares a text run with either arrow.
 function arrows(g,y,offset,size,left,right){
  g.save();
  g.fillStyle='#a6d9e9';g.font='600 '+size+'px "Segoe UI",sans-serif';
  if(left)g.fillText('‹',120-offset,y);
  if(right)g.fillText('›',120+offset,y);
  g.restore();
 }
 // The optional read-only dashboard always uses its original three destinations.
 let order,helpLines,helpEnd;
 const helpRows=5;
 const pagerButtons=Array.from(q('.pager').querySelectorAll('button'));
 const icons=pagerButtons.filter(el=>+el.dataset.viewId<3).map(el=>el.querySelector('svg').cloneNode(true)).reverse();
 function refreshLayout(){
  const ids=live?[2,1,0]:sim.order;
  order=[...ids,3,4];
  pagerButtons.forEach(el=>{
   const i=+el.dataset.viewId;
   if(i>=3)return;
   el.hidden=!ids.includes(i);
   if(el.hidden)return;
   const b=read(i);
   el.querySelector('span').textContent=b.name;
   el.querySelector('svg').replaceWith(icons[live?i:b.therapy?2:b.spa?1:0].cloneNode(true));
  });
  q('.site-picker').hidden=live;
  helpLines=['Back','Watch video','#Using the dial','Turn to pick a screen.','Press to start or stop.','#Temperature','Tap the temperature,',
   'turn to set the target,','then press to save.'];
  let spas=0;
  for(const i of ids){
   if(live)continue;
   const b=read(i);
   helpLines.push('#'+b.name);
   helpLines.push('Starts at '+fmt(sim.defaults[i])+'.');
   if(b.spa)spas++;
   if(b.therapy)helpLines.push('Filtration heats first.','Jets start 4° below','the target. Tap Jets',
    'to start them early.','Tap a spray to stop','and cancel auto jets.','Air waits for jets.',
    'If disconnected, auto','jets wait up to 5 min.','Tap Cancel jets to','stop the wait.');
   else if(b.spa)helpLines.push('Shared pool heating','pauses until you stop.');
   else helpLines.push('Stopping heat leaves','filtration on schedule.');
  }
  helpLines.push('#Lights','Filled means on.','Tap Lights and turn','to preview. Press to','apply or tap Back','to cancel.');
  if(spas)helpLines.push('The base matches','the lights while','the spa runs.');
  helpLines.push('#Daily log','Open Settings, then','Daily log. Turn for days.','Tap for minutes.');
  if(!live)helpLines.push('#Equipment names','In Settings, choose','Equipment, then tap','Rename. Turn to pick.','Press to save or use','Custom on the phone.',
   '#Change Wi-Fi','Open Network in','Settings. Turn to','Change Wi-Fi, then','press. Continue to','the simulated phone.',
   'Scan or join manually.','Check every controller','before confirming.');
  if(!live)helpLines.push('#Start temperature','Settings → Equipment','Tap Heat to and turn.','Press to save for the','next start.','#Heat estimates','Times are local. In','cold weather the','estimate uses the','likely peak. The set','temperature stays.','Near target means','close to that peak.');
  if(spas)helpLines.push('#Idle display','The active spa returns','after 15 seconds.');
  if(spas>1)helpLines.push('Two active spas','alternate every 15s.');
  helpLines.push('Back');
  helpEnd=helpLines.length-helpRows;
 }
 // Match HelpText in the 240px knob renderer. Leave the same clearance
 // between the outlined buttons as on the Equipment screen.
 const helpTop=[63,97,127,150,172];
 function helpY(r,offset){
  if(!offset)return helpTop[r];
  let y=offset===1?68:72;
  for(let k=offset+1;k<=offset+r;k++){
   if(k===helpLines.length-1)return 172;
   const heading=helpLines[k].startsWith('#')||helpLines[k-1].startsWith('#');
   y+=k===2?29:heading?26:22;
  }
  return y;
 }
 function drawHelp(g,print,offset){
  print('HELP',34,14,'#9cd7e8',700);
  helpLines.slice(offset,offset+helpRows).forEach((line,r)=>{
   const y=helpY(r,offset);
   if(line==='Back'||line==='Watch video')return button(g,120,y,line==='Back'?74:120,line,line!=='Back');
   const heading=line.startsWith('#');
   print(heading?line.slice(1):line,y,heading?15:14,heading?'#83e5da':'#e4eff8',heading?700:500,158);
  });
  g.fillStyle='#284759';g.fillRect(208,85,2,70);
  g.fillStyle='#83d9de';g.fillRect(208,85+58*offset/helpEnd,2,12);
  print('Turn to scroll',201,11,'#a3c2d6',500,106);
 }
 // Fixed fictional WPA QR (qrcode 1.5.4, level M). The simulator never reads a camera.
 const setupCode='WAVE4826';
 const qrRows=[
  '11111110110101101111001111111',
  '10000010010001000110001000001',
  '10111010100110011111001011101',
  '10111010000001000010101011101',
  '10111010001101010101001011101',
  '10000010111001000111001000001',
  '11111110101010101010101111111',
  '00000000011001100101000000000',
  '10100011010110111101000100101',
  '10111001010010111010111101011',
  '00011111110011111001101011000',
  '11100101100100000101101101011',
  '10101111110101111001111100010',
  '11001101001011011011110011101',
  '01000110101110000010101001001',
  '10100001011101001111111001110',
  '10001011001101011011001001001',
  '00110100011010001010000001001',
  '11010011101011111010101011111',
  '00110000010010100001101101011',
  '11011011010011111111111111010',
  '00000000110111111000100011110',
  '11111110110010010101101010001',
  '10000010011111001011100011010',
  '10111010001011010100111111101',
  '10111010010101001100110110000',
  '10111010110001110110101100111',
  '10000010011110010010110110001',
  '11111110100111000111100111011'
 ];
 function drawCode(g,x,y,unit,rows=qrRows){
  const side=(rows.length+8)*unit;
  g.fillStyle='#fff';g.fillRect(x,y,side,side);
  g.fillStyle='#061322';
  rows.forEach((line,row)=>{
   for(let col=0;col<line.length;col++)if(line[col]==='1')
    g.fillRect(x+(4+col)*unit,y+(4+row)*unit,unit,unit);
  });
 }
 drawCode(q('.scan-code').getContext('2d'),0,0,6);
 const phoneTitles={scan:'Wi-Fi setup',join:'Wi-Fi',manual:'Wi-Fi',connected:'Wi-Fi',setup:'192.168.4.1',checks:'Waterline',review:'Waterline'};
 const checkDuration=3600;
 function networkStatus(){openPage('Network',['Back','Change Wi-Fi'])}
 function startPhone(){
  openPage('Phone setup',['Cancel']);
  menu.phone='scan';
 }
 function networkPress(){
  const {page,pos}=menu;
  if(page==='Network'){
   if(!pos)return openPage('settings',settingsItems,settingsItems.indexOf('Network'));
   return openPage('Change Wi-Fi',['Cancel','Continue']);
  }
  if(page==='Change Wi-Fi'&&pos)return startPhone();
  exitSetup();
 }
 const installations=q('.installation');
 installations.onchange=()=>interact(()=>{});
 installations.innerHTML=Object.entries(DialSession.layouts).map(([id,layout])=>'<option value="'+id+'">'+layout.label+'</option>').join('');
 installations.value=sim.installation;
 const sites=new Map([[sim.installation,sim]]);
 function beginDiscovery(site,candidate,fromWifi){
  openPage('Checking',['Cancel']);
  menu.trial={site,candidate,fromWifi,found:site.discover(candidate)};
  menu.start=performance.now();
 }
 bind('.discover',()=>{
  if(live||!Object.hasOwn(DialSession.layouts,installations.value))return;
  const site=sites.get(installations.value)??newSite(installations.value);
  beginDiscovery(site,site.savedNetwork,false);
 });
 function exitSetup(){
  installations.value=sim.installation;
  if(menu?.page==='Rename')openPage('Equipment');
  else if(menu?.trial&&!menu.trial.fromWifi)home();
  else networkStatus();
 }
 function finishNetworkCheck(){
  // Only the phone's explicit confirmation may change the active site or network.
  if(live||moving||menu?.page!=='Checking'||performance.now()-menu.start<checkDuration)return;
  const trial=menu.trial;
  if(trial.found.length===trial.site.controllers.length){
   openPage('Review equipment',['Cancel']);
   noteInput();
  }else openPage('Wi-Fi unchanged',['Back']);
  menu.trial=trial;
 }
 function phoneStage(){
  if(live)return null;
  if(menu?.page==='Review equipment'||menu?.page==='Rename')return 'review';
  return menu?.trial?'checks':menu?.phone||null;
 }
 function nameOptions(b){
  const presets=DialSession.presets[b.spa?'spa':'pool'];
  return presets.includes(b.defaultName)?presets:[b.defaultName,...presets];
 }
 function nameValue(i){return q('.alias-'+i).value||q('.custom-'+i).value}
 function startRename(){
  if(live||menu?.page!=='Equipment')return;
  openPage('Rename');
 }
 // Both inputs edit one draft. Turning the ring changes just the highlighted row.
 function focusName(i){
  if(menu?.page!=='Rename')return;
  menu.bodyId=i;
  const current=nameValue(i);
  menu.items=[...nameOptions(sim.bodies[i])];
  if(!menu.items.includes(current))menu.items.push(current);
  menu.pos=menu.items.indexOf(current);
  sim.bodies.forEach((_,j)=>q('.row-'+j).classList.toggle('editing',j===i));
 }
 function choosePreset(){
  const i=menu.bodyId,value=menu.items[menu.pos];
  const preset=nameOptions(sim.bodies[i]).includes(value);
  q('.alias-'+i).value=preset?value:'';
  q('.custom-'+i).hidden=preset;
  if(!preset)q('.custom-'+i).value=value;
  q('.name-error').textContent='';
 }
 function showEquipment(){
  const rename=menu.page==='Rename';
  const site=rename?sim:menu.trial.site;
  const found=rename?sim.controllers:menu.trial.found;
  q('.review-title').textContent=rename?'Rename equipment':'Review equipment';
  q('.confirm-site').textContent=rename?'Save names':'Confirm equipment';
  q('.review-intro').textContent=rename?'Turn the ring for presets or choose Custom… here to type a name.':
   found.length+' IntelliCenter'+(found.length===1?'':'s')+' found on '+menu.trial.candidate.name+'. Review the names from Pentair properties.';
  // Source labels and custom names enter the page only as text or field values.
  q('.panel-list').innerHTML=found.map(panel=>
   '<div class="panel-group"><h3 class="property-'+panel.id+'"></h3><small>IntelliCenter '+panel.id+' · '+panel.type+'</small>'+
   '<div class="name-columns"><span>Pentair</span><span>Waterline</span></div>'+
   panel.ids.map(i=>{
    const type=site.bodies[i].spa?'Spa':'Pool';
    return '<div class="name-row row-'+i+'"><label class="source-'+i+'" for="alias-'+i+'"></label>'+
     '<select class="alias-'+i+'" id="alias-'+i+'" aria-label="IntelliCenter '+panel.id+' '+type+' name"></select>'+
     '<input class="custom-'+i+'" aria-label="Custom '+type+' name for IntelliCenter '+panel.id+'" placeholder="Up to 16 characters" maxlength="16" autocomplete="off" hidden></div>';
   }).join('')+'</div>').join('');
  for(const panel of found)q('.property-'+panel.id).textContent=panel.propertyName||'Unnamed property';
  site.bodies.forEach((b,i)=>{
   const select=q('.alias-'+i),input=q('.custom-'+i);
   const options=nameOptions(b);
   select.replaceChildren(...options.map(n=>new Option(n,n)),new Option('Custom…',''));
   q('.source-'+i).textContent=b.panelNames.join(' / ');
   input.hidden=options.includes(b.name);
   select.value=input.hidden?b.name:'';
   input.value=input.hidden?'':b.name;
   input.oninput=select.oninput=()=>focusName(i);
   select.onchange=()=>{
    input.hidden=!!select.value;
    if(!input.hidden)input.focus();
   };
  });
  if(rename)focusName(selected);
 }
 function saveEquipment(){
  const rename=menu.page==='Rename';
  const site=rename?sim:menu.trial.site;
  const labels=site.bodies.map((_,i)=>nameValue(i));
  const error=rename?site.rename(labels):site.confirm(menu.trial.candidate,labels);
  if(error){q('.name-error').textContent=error;return}
  if(sim!==site){
   sim=site;
   q('.import-result').textContent='';
   sites.set(sim.installation,sim);
   selected=sim.order[0];
   last=Date.now();
  }
  installations.value=sim.installation;
  refreshLayout();
  if(menu.trial?.fromWifi){menu.page='Wi-Fi saved';menu.items=['Back']}
  else home();
 }
 phoneAction('.confirm-site','review',saveEquipment);
 function clearPhone(){
  q('.panel-list').textContent=q('.name-error').textContent='';
  for(const field of ['.temporary-network','.join-key','.setup-code','.typed-name','.home-key'])q(field).value='';
  q('.network-name').value='';
  q('.other-network').hidden=true;
  q('.join-error').textContent=q('.setup-error').textContent='';
 }
 function phoneAction(selector,stage,fn){
  bind(selector,()=>{if(phoneStage()&&(!stage||phoneStage()===stage))fn()});
 }
 phoneAction('.phone-cancel',null,exitSetup);
 phoneAction('.phone-back',null,()=>{
  if(menu.phone==='setup')menu.phone='connected';
  else if(menu.phone)menu.phone='scan';
 });
 phoneAction('.scan','scan',()=>{menu.phone='join'});
 phoneAction('.manual','scan',()=>{menu.phone='manual'});
 phoneAction('.join','join',()=>{menu.phone='connected'});
 phoneAction('.join-manual','manual',()=>{
  if(q('.temporary-network').value!=='Waterline-Demo')return q('.join-error').textContent='Choose Waterline-Demo.';
  if(q('.join-key').value!==setupCode)return q('.join-error').textContent='Check the password on the knob.';
  menu.phone='connected';
 });
 phoneAction('.portal','connected',()=>{menu.phone='setup'});
 phoneAction('.connect','setup',()=>{
  const error=q('.setup-error');
  if(q('.setup-code').value.trim().toUpperCase()!==setupCode)return error.textContent='Check the setup code on the knob.';
  const name=q('.network-name').value;
  const candidate=sim.networks.find(n=>n.name===(name==='other'?q('.typed-name').value.trim():name));
  if(!candidate)return error.textContent='Choose a demo network or type Garden.';
  if(q('.home-key').value!=='sunbeam8')return error.textContent='Use the demo password sunbeam8.';
  beginDiscovery(sim,candidate,true);
 });
 phoneAction('.retry','checks',()=>{if(menu.page==='Wi-Fi unchanged')startPhone()});
 phoneAction('.done','checks',()=>{if(menu.page!=='Checking')networkStatus()});
 q('.network-name').onchange=()=>interact(()=>{
  q('.other-network').hidden=q('.network-name').value!=='other';
  q('.typed-name').value='';
 });
 q('.phone').oninput=()=>interact(()=>{q('.name-error').textContent='';q('.join-error').textContent=q('.setup-error').textContent=''});
 q('.phone').onkeydown=e=>{
  if(e.key==='Escape')interact(exitSetup);
  if(e.key==='Enter'&&!e.repeat&&e.target.tagName==='INPUT'){
   e.preventDefault();
   if(phoneStage()==='review')q('.confirm-site').focus();
   else q(menu?.phone==='manual'?'.join-manual':'.connect').click();
  }
 };
 function checkPhase(){
  const count=menu.trial.site.controllers.length+1;
  return menu.page==='Checking'?Math.min(count-1,Math.floor((performance.now()-menu.start)*count/checkDuration)):count;
 }
 function updateChecks(){
  const {site,candidate,found,fromWifi}=menu.trial;
  const checking=menu.page==='Checking',saved=menu.page==='Wi-Fi saved',phase=checkPhase();
  const set=(selector,text)=>{const el=q(selector);if(el.textContent!==text)el.textContent=text};
  set('.check-title',checking?'Finding equipment':saved?'Wi-Fi saved':'Wi-Fi unchanged');
  set('.check-message',checking?(fromWifi?'Keeping '+sim.savedNetwork.name+' while checking '+candidate.name+'.':
   'Looking for IntelliCenters on '+candidate.name+'…'):
   saved?'The knob is using '+candidate.name+'. Your dials are ready.':
   candidate.name+' failed the check. The knob is still using '+sim.savedNetwork.name+'.');
  [candidate.joined,...site.controllers.map(panel=>found.includes(panel))].forEach((ok,i)=>{
   const selector='.check-'+i;
   const skipped=i>0&&phase>=1&&!candidate.joined;
   set(selector,skipped?'Skipped':phase<i?'Waiting':phase===i?(i?'Searching…':'Checking…'):ok?(i?'Found':'Connected'):(i?'Offline':'Failed'));
   q(selector).dataset.state=skipped||phase<=i?'':ok?'ok':'failed';
  });
  q('.retry').hidden=checking||saved;
  q('.done').hidden=checking;
  q('.done').classList.toggle('phone-primary',saved);
  q('.phone-cancel').hidden=!checking;
 }
 let shownPhone=null;
 function updatePhone(){
  const stage=phoneStage();
  if(stage!==shownPhone){
   clearPhone();
   q('.phone-bay').hidden=!stage;
   q('.desk').hidden=!!stage;
   shownPhone=stage;
   if(!stage){installations.value=sim.installation;return}
   q('.phone-body').querySelectorAll('[data-phone]').forEach(el=>el.hidden=el.dataset.phone!==stage);
   q('.phone-place').textContent=phoneTitles[stage];
   q('.phone-back').hidden=stage==='scan'||stage==='checks'||stage==='review';
   q('.phone-cancel').hidden=false;
   if(stage==='review')showEquipment();
   if(stage==='checks'){
    q('.phone-checks').innerHTML=['Wi-Fi',...menu.trial.site.controllers.map(c=>'IntelliCenter '+c.id)].map((label,i)=>
     '<div><dt>'+label+'</dt><dd class="check-'+i+'"></dd></div>').join('');
   }
   if(stage==='setup'){
    const select=q('.network-name');
    // Only names from the fixed list of fictional profiles can enter the model.
    select.innerHTML='<option value="">Choose a network</option>'+sim.networks.map(n=>
     '<option value="'+n.name+'">'+n.name+(n===sim.savedNetwork?' (current)':'')+'</option>').join('')+
     '<option value="other">Other…</option>';
   }
  }
  if(stage==='checks')updateChecks();
 }
 const onlineLabel=()=>sim.controllers.some(c=>c.loss)?'Checking connection':sim.controllers.length===1?'Controller online':'Both controllers online';
 function networkInfo(){
  if(!menu)return null;
  const {page,trial}=menu;
  const saved=sim.savedNetwork.name;
  switch(page){
   case 'Network':return {
    title:'Network',lines:[saved,onlineLabel()],
    hint:'Turn to Change Wi-Fi and press to review.',
    detail:'Viewing network status leaves the saved connection and running spa sessions alone.'
   };
   case 'Change Wi-Fi':return {
    title:'Change Wi-Fi?',lines:['We’ll keep '+saved+' until',sim.controllers.length===1?'the controller responds.':'both controllers respond.'],
    hint:'Turn to Continue, then use Press display.',
    detail:'Continue opens the simulated phone. You’ll have five minutes between steps. Cancel or wait 15 seconds here to keep '+saved+'.'
   };
   case 'Phone setup':{
    const manual=menu.phone==='manual',connected=['connected','setup'].includes(menu.phone);
    return {
     title:manual?'Join Wi-Fi':connected?'Setup code':'Scan to join',
     lines:manual?['Waterline-Demo',setupCode]:connected?[setupCode,'192.168.4.1']:['Waterline-Demo'],
     hint:manual?'Enter the temporary password on the simulated phone.':
      menu.phone==='setup'?'Try Garden to find all equipment or Guest to test an unreachable controller.':
      menu.phone==='join'?'Choose Join on the phone to connect to Waterline-Demo.':
      connected?'Open the setup page on the simulated phone.':'Use the simulated phone to scan or join manually.',
     detail:'Setup closes after five minutes without input. Cancel to keep '+saved+'.'
    };
   }
   case 'Review equipment':return {
    title:'Equipment',lines:[trial.found.length===1?'1 controller':trial.found.length+' controllers','Confirm on phone'],
    hint:'Choose preset or custom names on the phone. Cancel keeps your current dials.',
    detail:'No changes until you confirm.'
   };
   case 'Checking':return {
    title:'Discovering',lines:[trial.candidate.name,checkPhase()===0?'Checking Wi-Fi…':
     !trial.candidate.joined?'Unable to connect':'IntelliCenter '+trial.site.controllers[checkPhase()-1].id+'…'],
    hint:'Press or tap Cancel to keep your current setup.',
    detail:'Looking for controllers on the simulated network.'
   };
   case 'Wi-Fi saved':case 'Wi-Fi unchanged':{
    const missing=trial.site.controllers.filter(c=>!trial.found.includes(c));
    return {
     title:page,lines:[trial.candidate.name,!trial.candidate.joined?'Wi-Fi failed':
      missing.length>1?'Both offline':missing.length?trial.site.bodies[missing[0].ids[0]].name+' offline':onlineLabel()],
     hint:'Press or tap Back to see network status.',
     detail:'Using '+saved+' in this demo.'
    };
   }
   default:return null;
  }
 }
 function drawNetwork(g,print,info){
  const {page,pos,items}=menu;
  if(page==='Phone setup'){
   if(info.title==='Scan to join'){
    print('SCAN TO JOIN',36,13,'#aedcee',700,116);
    drawCode(g,64.5,48,3);
    print(info.lines[0],170,13);
   }else{
    const manual=menu.phone==='manual';
    print(info.title.toUpperCase(),48,14,'#aedcee',700,135);
    if(manual){
     print(info.lines[0],83,19);
     print('Password',111,13,'#aedcee');
     print(setupCode,138,22,'#8de5d9');
    }else{
     print(setupCode,91,24,'#8de5d9');
     print('Setup page',125,13,'#aedcee');
     print(info.lines[1],145,16);
    }
   }
   return button(g,120,195,84,'Cancel');
  }
  const confirm=page==='Change Wi-Fi';
  print(info.title.toUpperCase(),44,14,'#aedcee',700,141);
  print(info.lines[0],79,confirm?15:21,'#f4fbff',confirm?500:650,169);
  print(info.lines[1],101,confirm?15:13,confirm?'#f4fbff':page==='Wi-Fi unchanged'?'#ffc878':'#a7d2e7',500,176);
  if(page==='Review equipment')print(menu.trial.site.bodies.length+(menu.trial.site.bodies.length===1?' dial':' dials'),141,16,'#8de5d9');
  if(page==='Wi-Fi saved'||page==='Wi-Fi unchanged')print('Using '+sim.savedNetwork.name,141,16,'#8de5d9');
  if(items.length===1)return button(g,120,187,90,items[0]);
  items.forEach((label,j)=>button(g,120,135+j*36,130,label,j===pos));
  print('Press to select',201,11,'#abd6e6',500,108);
 }
 function drawMenu(g,print){
  const {items,pos,page}=menu;
  const network=networkInfo();
  if(network)return drawNetwork(g,print,network);
  if(page==='help')return drawHelp(g,print,pos);
  if(page==='video'){
   print('Scan for video',32,13,'#a9dbe6',600,114);
   drawCode(g,46,44,4,trainingQr);
   return button(g,120,207,74,'Back');
  }
  if(page==='About'){
   if(!pos){
    print(aboutLines[0],47,20,'#f4fbff',700,135);
    print(aboutLines[1],73,14,'#a9dbe6');
    print(aboutLines[2],105,14,'#f4fbff',600,185);
    print(aboutLines[3],128,15,'#8de5d9');
    print('Turn for notices',157,12,'#afcbe2');
   }else{
    print('NOTICES',41,14,'#9cd7e8',700);
    credits.slice(pos-1,pos+4).forEach((line,k)=>print(line,65+k*23,14,'#e4eff8',500,163));
    g.fillStyle='#284759';g.fillRect(208,85,2,70);
    g.fillStyle='#83d9de';g.fillRect(208,85+58*(pos-1)/(credits.length-5),2,12);
   }
   return backButton(g);
  }
  const name=read(selected).name.toUpperCase();
  if(page==='settings'){
   print('SETTINGS',43,14,'#a9dbe6',700);
   const first=Math.max(0,Math.min(items.length-3,pos-1));
   items.slice(first,first+3).forEach((text,j)=>{
    const active=first+j===pos,y=83+35*j;
    if(active){g.fillStyle='#16465d';g.beginPath();g.roundRect(38,y-16,164,32,16);g.fill()}
    print(text,y,active?16:14,active?'#f4fbff':'#a4bed6',active?650:500,142);
   });
   print('Press to select',191,12,'#abd6e6');
   return;
  }
  if(page==='Rename'){
   const b=sim.bodies[menu.bodyId];
   print('RENAME',41,14,'#a9dbe6',700);
   print(b.name,67,13,'#d9edf5',600,145);
   arrows(g,107,86,23,pos>0,pos<items.length-1);
   print(items[pos]||'Custom…',107,21,'#8de5d9',650,149);
   const error=q('.name-error').textContent;
   print(error?(error.includes('different')?'Name already used':'Check name'):'Press to save',147,14,error?'#ffc878':'#ade1ef');
   return button(g,120,187,90,'Cancel');
  }
  if(page==='colors'){
   print(name,41,14,'#d9edf5',700,125);
   print('LIGHTS',64,11,'#90b4c9',650);
   arrows(g,109,79,22,pos>0,pos<items.length-1);
   print(colors[pos],109,24,'#f4fbff',650,137);
   if(colors[pos]==='Restore')print('Original · '+previewColor(),136,12,'#a8d9e8');
   print('Press to apply',160,14,'#b6eefa');
  }else if(page==='Heat to'){
   print(name,43,14,'#c8deef',700,123);
   print('Next start',63,14,'#92d0de');
   print(fmt(items[pos]),109,39);
   arrows(g,109,74,23,pos>0,pos<items.length-1);
   print('Press to save',155,14,'#ade1ef');
  }else if(page==='Brightness'||page==='Demo speed'){
   print(page.toUpperCase(),51,14,'#b2deea',650);
   print(items[pos]+(page==='Brightness'?'%':'×'),107,39);
   print('Press to save',157,14,'#a6dfef');
  }else{
   const m=sim.master,b=read(selected);
   const lines=b.therapy?
    [b.name,sim.masterMode,'Filter heat '+(m.filtrationHeat?'on':'off'),'Therapy heat '+(m.therapyHeat?'on':'off')]:
    [b.name,status(b),'Heat '+(b.on?'enabled':'off'),'Light · '+b.light];
   print(page.toUpperCase(),39,13,'#a7d2e7');
   lines.forEach((line,k)=>print(line,65+21*k,k?14:17,k?'#b2cedf':'#fff',600,k?172:132));
   if(sim.order.length>1)arrows(g,65,79,23,true,true);
   button(g,65,158,84,'Rename');
   button(g,163,158,106,'Heat to '+fmt(sim.defaults[selected]));
  }
  backButton(g);
 }
 function press(){
  if(book){home();return}
  if(edit!==null){sim.adjust(selected,edit);home();return}
  if(menu){
   const {page,items,pos}=menu,choice=items[pos];
   if(!live&&networkInfo())return networkPress();
   if(page==='help')return home();
   if(page==='video')return openPage('help');
   if(page==='About')return settings('About');
   if(page==='Heat to'){
    if(sim.setDefault(selected,choice)){
     try{localStorage.setItem(defaultsKey(sim.installation),JSON.stringify(sim.defaults))}catch{}
     refreshLayout();
    }
    return openPage('Equipment');
   }
   if(page==='Equipment')return startRename();
   if(page==='Rename')return saveEquipment();
   if(page==='settings'){
    if(choice==='Back')return home();
    if(choice==='Daily log'){menu=null;browse();return}
    if(choice==='Network'&&!live)return networkStatus();
    if(choice==='Brightness')return openPage(choice,[25,50,75,100],brightness/25-1);
    if(choice==='Demo speed')return openPage(choice,[1,60,300],[1,60,300].indexOf(speed));
    return openPage(choice);
   }
   if(page==='colors'&&!live)sim.setColor(selected,previewColor());
   if(page==='Brightness')brightness=choice;
   if(page==='Demo speed'){speed=choice;q('.speed').value=String(speed)}
   home();return;
  }
  if(utility===4)return openPage('help');
  if(utility===3)return settings();
  if(live||sim.loss(selected))return;
  if(sim.paused(selected))selected=sim.attachedSpa(selected);
  else sim.toggle(selected);
 }
 function jets(g,now,b){
  for(const side of [-1,1]){
   g.save();g.translate(120,90);g.scale(side,1);g.lineCap='round';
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
   g.fillText(s,43,89+(k-(lines.length-1)/2)*15,45);
  });
  g.restore();
 }
 function button(g,cx,y,w,label,on=false,queued=false){
  g.beginPath();g.roundRect(cx-w/2,y-15,w,30,15);
  g.fillStyle=on?'#8de5d9':'#102c40';g.fill();
  g.strokeStyle=on?'#8de5d9':'#42748a';g.lineWidth=1;g.stroke();
  g.textAlign='center';g.textBaseline='middle';g.font='600 14px "Segoe UI",sans-serif';
  g.fillStyle=on?'#073544':'#d3f7ff';g.fillText(label,cx+(queued?8:0),y,w-10);
  if(queued){
   g.strokeStyle='#8de5d9';g.lineWidth=1.5;
   g.beginPath();g.arc(cx-17,y,5,0,Math.PI*2);g.stroke();
   g.beginPath();g.moveTo(cx-17,y-3);g.lineTo(cx-17,y);g.lineTo(cx-14,y+1);g.stroke();
  }
 }
 function backButton(g){button(g,120,192,74,'Back')}
 function draw(now){
  const i=selected,b=read(i),g=ctx;
  const statusScreen=!utility&&!inPage(),warming=statusScreen&&!b.link&&b.phase==='warming';
  const angle=warming&&!reduced.matches?now/1200:0;
  const preview=menu?.page==='colors'?palette[previewColor()]:null;
  const stops=preview?[...preview,preview[0]]:warming?['#ff4f50','#ff5248','#318bff','#35baff','#ff4f50']:
   statusScreen&&!b.link&&b.phase==='ready'?['#ff5845','#ff8470','#fa393f','#ff5845']:null;
  // The glass previews a selection. The base follows only the applied spa light.
  const light=palette[b.light];
  const glow=!!(light&&b.spa&&b.on&&!live&&!b.link&&(statusScreen||menu?.page==='colors'));
  const show=glow&&light.length>1&&!reduced.matches;
  knob.classList.toggle('lit',glow);
  knob.classList.toggle('show',show);
  if(glow)knob.style.setProperty('--ambient',light[show?Math.floor(now/3000)%light.length:0]);
  else knob.style.removeProperty('--ambient');
  const level=menu?.page==='Brightness'?menu.items[menu.pos]:brightness;
  const poolHeating=live?read(0).active:sim.bodies.some(o=>!o.spa&&o.on);
  canvas.style.filter='brightness('+Math.round((dim?(poolHeating ? .7 : .5):1)*level)+'%)';
  g.fillStyle='#061322';g.fillRect(0,0,240,240);
  const arc=(r,w,color,start=0,end=2*Math.PI)=>{
   g.beginPath();g.arc(120,120,r,start,end);g.lineWidth=w;g.strokeStyle=color;g.stroke();
  };
  if(stops){
   const band=g.createConicGradient(angle,120,120);
   stops.forEach((c,j)=>band.addColorStop(j/(stops.length-1),c));
   arc(113,9,band);
  }else arc(114,2,'#1d384b');
  for(let j=0;j<60;j++)arc(stops?103:107,j%5?1.5:4,j%5?'#233b50':'#4a6479',j*Math.PI/30,j*Math.PI/30+0.012);
  function print(str,y,size,color='#f4fbff',weight=600,max=180){
   g.textAlign='center';g.textBaseline='middle';g.font=weight+' '+size+'px "Segoe UI",sans-serif';g.fillStyle=color;
   g.fillText(str,120,y,max);
  }
  function temperature(value,y){
   const digits=fmt(value).replace('°','');
   print(digits,y,54,'#f6fbff',650,102);
   if(value!=null){
    g.strokeStyle='#f6fbff';g.lineWidth=2.6;
    g.beginPath();g.arc(126+Math.min(g.measureText(digits).width,102)/2,y-15,4.5,0,2*Math.PI);g.stroke();
   }
  }
  if(menu)return drawMenu(g,print);
  if(book)return drawBook(g,print);
  if(utility===4){
   print('HELP',50,16,'#d5e5f4',700);
   g.beginPath();g.arc(120,108,26,0,Math.PI*2);
   g.lineWidth=2.5;g.strokeStyle='#96d9e5';g.stroke();
   print('?',107,34,'#96d9e5',600);
   print('Press to open',170,16);return;
  }
  if(utility===3){
   print('SETTINGS',50,16,'#d5e5f4',700);
   g.lineCap='round';
   for(let j=0;j<3;j++){
    const y=91+17*j,x=[112,131,106][j];
    g.strokeStyle='#96d9e5';g.lineWidth=3;g.beginPath();g.moveTo(94,y);g.lineTo(146,y);g.stroke();
    g.beginPath();g.arc(x,y,5,0,Math.PI*2);g.fillStyle='#061322';g.fill();g.stroke();
   }
   g.lineCap='butt';print('Press to open',170,16);return;
  }
  const name=b.name.toUpperCase();
  if(edit!==null){
   print(name,39,14,'#c8deef',700,124);
   print('Set target',65,14,'#92d0de');
   temperature(edit,109);
   print('−                       +',109,23,'#8ed1ea',500,162);
   print('Press to save',156,14,'#ade1ef');
   backButton(g);return;
  }
  if(live){
   print(name,45,15,'#d1e4ee',700,130);
   temperature(b.temp,101);print(message(b),147,16,'#bce4fa');
   print(b.mode||'Read only',181,13,'#a5c8db',550,138);return;
  }
  if(b.link){
   const {seconds,label}=b.link;
   print(name,43,15,'#d6e6f4',700,128);
   if(!b.on||b.phase==='paused')print(status(b),90,24);
   else temperature(seconds<=900?b.temp:null,90);
   print(label||'Last reading',132,16,seconds>=180?'#ffc878':'#a8deff');
   print(age(seconds)+' ago',155,13,'#bbcee2');
   if(canCancel())button(g,120,187,114,'Cancel jets');
   return;
  }
  if(b.phase==='off'){
   print(name,47,16,'#e0eff8',700,138);
   g.strokeStyle='#88dfed';g.lineWidth=4.2;g.lineCap='round';
   g.beginPath();g.arc(120,100,21,-.31*Math.PI,1.31*Math.PI);g.stroke();
   g.beginPath();g.moveTo(120,75);g.lineTo(120,98);g.stroke();g.lineCap='butt';
   print(b.spa?'Press to start spa':'Press to heat pool',146,16,'#f4fbff',600,164);
   button(g,120,187,82,'Lights',!!light);
   return;
  }
  if(b.phase==='paused'){
   print(name,45,15,'#d9e6f0',700);
   print(b.on?'Heat paused':'Heat off',93,22);
   print(sim.bodies[sim.attachedSpa(i)].name+' is on',121,15,'#adddec');
   print('Press to view spa',151,14);
   button(g,120,187,82,'Lights',!!light);return;
  }
  print(name,44,15,'#d6e6f4',700,120);
  if(b.therapy&&!b.jets)drawJetHint(g,b);
  if(b.jets)jets(g,reduced.matches?315:now,b);
  temperature(b.temp,92);
  print(message(b),133,16,b.phase==='ready'?'#ffafa0':'#a8deff',600,182);
  if(b.spa)button(g,81,168,67,'Air',b.blower,b.airRequested&&!b.jets);
  button(g,b.spa?158:120,168,b.spa?72:82,'Lights',!!light);
  print('Press to stop',194,13,'#c4dbe9',500,128);
  print(b.spa?'spa':'pool heat',209,13,'#c4dbe9',500,94);
 }
 function canCancel(){
  const b=sim.bodies[selected];
  return !live&&!!sim.loss(selected)&&b.therapy&&b.on&&!b.jets&&!b.jetsOff;
 }
 const age=seconds=>seconds<60?seconds+'s':Math.floor(seconds/60)+'m';
 // Save only synthetic events. Names, Wi-Fi, imported telemetry and controls
 // never enter browser storage. Some browsers disable storage for file URLs.
 const journalKey=site=>'waterline.demo.events.1.'+site.installation;
 const savedEvents=new WeakMap();
 let lastEventShown;
 function demoTools(b,page){
  if(live)return;
  if(!savedEvents.has(sim)){
   try{
    const prior=JSON.parse(localStorage.getItem(journalKey(sim))||'[]');
    if(Array.isArray(prior)&&prior.every(e=>e&&Number.isFinite(e.time)&&typeof e.event==='string'))
     sim.events=prior.concat(sim.events).slice(-256);
   }catch{}
  }
  if(savedEvents.get(sim)!==sim.events.at(-1)){
   savedEvents.set(sim,sim.events.at(-1));
   try{localStorage.setItem(journalKey(sim),JSON.stringify(sim.events))}catch{}
  }
  if(lastEventShown!==sim.events.at(-1)){
   lastEventShown=sim.events.at(-1);
   q('.event-list').textContent=sim.events.slice(-3).reverse().map(e=>hhmm(e.time/60)+' · '+e.event+(e.mode?' · '+e.mode:'')).join('\n');
  }
  const spa=sim.bodies[sim.therapy];
  q('.cold').hidden=!spa;
  q('.cold').disabled=!spa||spa.on||!!sim.loss(sim.therapy);
  q('.linkTest').disabled=page||!!utility;
  q('.linkTest').textContent=b.link?'Reconnect':'Disconnect';
  q('.sim-state').textContent=b.link?b.name+' · No reply for '+age(b.link.seconds)+'. '+(canCancel()?'Automatic jets wait up to 5 min.':'Controls paused.'):
   (spa&&!spa.on&&!sim.cold?'Cold evening starts '+spa.name+' at 78° with 40° air. ':sim.air+'° air · ')+
   'Disconnect simulates a missing reply from the selected controller.';
 }
 function update(){
  updatePhone();
  const i=selected,b=read(i),page=inPage(),queued=b.airRequested&&!b.jets;
  const network=networkInfo();
  const active=!live&&!utility&&!b.link&&b.on&&b.phase!=='paused';
  const color=previewColor(),swatches=palette[color];
  q('.lightChoice').setAttribute('aria-pressed',String(!!palette[b.light]));
  q('.lightChoice').setAttribute('aria-label','Lights · '+(b.light||'Off'));
  q('.lightChoice i').style.background=!swatches?'#243f50':swatches.length===1?swatches[0]:'linear-gradient(120deg,'+swatches.join(',')+')';
  q('.lightChoice span').textContent=(menu?.page==='colors'?'Preview · ':'Lights · ')+color;
  q('.lightChoice').hidden=live||utility||!!b.link||(page&&menu?.page!=='colors');
  q('.rename').hidden=live||menu?.page!=='Equipment';
  q('.browse').hidden=!page;
  q('.logMode').hidden=!book;
  q('.logMode').textContent=book?.list?'Graph':'List';
  q('.targetEdit').hidden=!active||page;
  q('.targetEdit').textContent='Target · '+fmt(b.target);
  q('.airButton').hidden=!b.spa||!active||page;
  q('.airButton').disabled=!!b.jetsOff;
  q('.airButton').setAttribute('aria-pressed',String(!!b.airRequested));
  q('.airButton').dataset.queued=String(!!queued);
  q('.airButton').textContent=queued?'Air queued':b.blower?'Air on':'Air off';
  q('.near').hidden=!live&&sim.therapy<0;
  q('.near').disabled=page||utility||b.link||!b.therapy||!b.on||b.jets||b.jetsOff;
  q('.skip').disabled=page||utility||b.link||b.phase!=='warming'||(!live&&b.temp>=sim.limit(i));
  q('.skip').textContent=!live&&sim.limit(i)<b.target?'Skip to peak':'Skip to target';
  q('.clock').textContent=hhmm(sim.startMinute+sim.now);
  q('.pager').querySelectorAll('button').forEach(el=>{
   const k=+el.dataset.viewId;
   el.setAttribute('aria-pressed',String((['help','video'].includes(menu?.page)?4:network||['settings','About'].includes(menu?.page)?3:view())===k));
   if(k>=3||el.hidden)return;
   const v=read(k);
   el.querySelector('small').textContent=v.link?v.link.label||'Last reading':v.phase==='warming'||v.phase==='ready'?fmt(v.temp)+' · '+status(v):status(v);
   el.dataset.phase=v.phase;
  });
  q('.mode')?.querySelectorAll('button').forEach((el,k)=>el.setAttribute('aria-pressed',String(!!k===live)));
  q('.demo-tools').hidden=live;
  demoTools(b,page);
  q('.isolation').textContent=live?'Live readings · Controls disabled':
   installations.value!==sim.installation?'Choose Discover to review this installation before switching.':'Simulated water and lights. No equipment commands.';
  q('.push').textContent='Press display';
  q('.push').disabled=!!b.link&&!page&&!utility;
  q('.routing').textContent=live?'The dashboard only displays readings. Switch to Demo to try the controls.':
   network?network.detail:
   utility===4||['help','video'].includes(menu?.page)?'After 15 seconds without input, Help returns to the active spa, pool or last dial.':
   utility?'Press to open settings for '+b.name+'. Inactive menus return to the dial after 15 seconds.':
   book?'Turn the ring to browse days or minutes. Tap the graph or list to switch views.':
   menu?.page==='colors'?'Preview a color on the display. Press to apply it, or choose Restore for '+b.originalLight+'.':
   menu?.page==='Heat to'?'The next start uses this temperature. A running session keeps its current target.':
   menu?'These settings are local to the simulator. The dial returns after 15 seconds of inactivity.':
   edit!==null?'Changes apply to this session. The next start uses '+fmt(sim.defaults[i])+'.':
   b.link?'Waiting for a verified reading. Use Reconnect in Heating & connection tests.':
   b.therapy?(!b.on?b.name+' heats in Filtration. Jets start at '+fmt(sim.defaults[i]-4)+' for a '+fmt(sim.defaults[i])+' target.':
    b.jets?'Therapy is on. Tap a spray to return to Filtration.':b.jetsOff?'Filtration is on. Tap Jets to resume Therapy.':
    'Heating in Filtration. Tap Jets to start Therapy early.'+(queued?' Air is queued.':' Air can wait for jets.')):
   b.spa?'Heating pauses for '+sim.bodies[sim.controllers[b.controller].ids[0]].name+' until you stop the spa.':
   b.phase==='paused'?sim.bodies[sim.attachedSpa(i)].name+' has priority. Press the display to view the spa.':b.name+' heat starts at '+fmt(sim.defaults[i])+'. Turning it off leaves scheduled filtration alone.';
  q('.instructions').textContent=
   network?network.hint:
   book?'Tap Back to return to the dial.':
   menu?.page==='help'?'Tap Watch video for a QR code or turn to scroll.':
   menu?.page==='video'?'Scan the code with your phone. Tap Back to return to Help.':
   menu?.page==='About'?'Turn for license credits. Press or tap Back to return to Settings.':
   menu?.page==='settings'?'Turn to choose a setting. Press to open it.':
   menu?.page==='Equipment'?(sim.order.length>1?'Tap the arrows to switch equipment. ':'')+'Tap Rename or Heat to for '+b.name+'.':
   menu?.page==='Rename'?'Turn for presets. Press to save all names, or tap Cancel to discard changes.':
   menu&&menu.items.length===0?'Tap Back to return to the dial.':
   page?'Turn to adjust. Press to save or tap Back to cancel.':
   utility?'Use Press display to open. Turn to switch screens.':
   live?'Turn to browse. Open Settings for the daily log.':
   b.link?(canCancel()?'Tap Cancel jets to cancel the automatic start.':'Controls paused until the controller responds.'):
   active?'Tap the temperature to adjust it. Press the glass away from controls to stop.':
   (b.phase==='paused'?'Press to view '+sim.bodies[sim.attachedSpa(i)].name+'.':'Turn to choose. Click the power symbol or Press display to start.');
  canvas.setAttribute('aria-label',utility===4?'Help, press to open':utility?'Settings, press to open':
   network?[network.title,...network.lines,menu.items[menu.pos],'Saved network '+sim.savedNetwork.name].join(', '):
   menu?.page==='help'?'Help, '+helpLines.slice(menu.pos,menu.pos+helpRows).join(' ').replaceAll('#',''):
   menu?.page==='video'?'Watch video, scan QR code for https://youtu.be/cwrHpvNtZOs, Back':
   menu?.page==='About'?'About, '+(menu.pos?credits.slice(menu.pos-1,menu.pos+4):aboutLines).join(', ')+', Back':
   menu?.page==='Equipment'?'Equipment, '+b.name+', Rename, Heat to '+fmt(sim.defaults[i])+', Back':
   menu?.page==='Heat to'?'Heat to '+fmt(menu.items[menu.pos])+', next start, '+b.name+', Press to save, Back':
   menu?.page==='Rename'?'Rename, '+menu.items[menu.pos]+', '+(q('.name-error').textContent||'Press to save')+', Cancel':
   menu?menu.page+', '+(menu.items[menu.pos]??'Back'):book?b.name+' '+book.key+' '+(book.list?'list':'graph'):
   b.link?b.name+', '+(b.link.label||'Last reading')+', '+age(b.link.seconds)+' ago'+(canCancel()?', Cancel jets':''):
   edit!==null?'Set target '+fmt(edit):b.name+', '+(b.phase==='off'||b.phase==='paused'?status(b):fmt(b.temp)+', '+message(b))+
   (active&&b.spa?', '+jetText(b)+(b.blower?', air on':queued?', air queued':''):''));
  draw(performance.now());
 }
 const idlePeriod=15000;
 let idleSlot=0;
 function noteInput(){
  idleSince=performance.now();idleSlot=0;dim=false;
 }
 function step(){
  const now=Date.now();
  sim.advance(Math.max(0,now-last)*speed/60000);last=now;
  if(book&&!live)groupDays();
  const idle=performance.now()-idleSince;
  // Allow time to transcribe the setup code and complete the phone form.
  if((menu?.page==='Phone setup'||phoneStage()==='review')&&idle<300000)return false;
  const running=live?[2,1].filter(i=>read(i).active):sim.order.filter(i=>sim.bodies[i].spa&&sim.bodies[i].on);
  const slot=Math.floor(idle/idlePeriod);
  let expired=false;
  if(running.length&&slot>idleSlot){
   const wasPage=utility||inPage();
   let index=running.indexOf(selected);
   // First leave an editor or a non-spa view. Once a spa is visible,
   // advance one spa per idle interval, even after a suspended tab.
   const turns=slot-idleSlot-(wasPage||index<0?1:0);
   const next=running[(Math.max(0,index)+turns)%running.length];
   expired=!!wasPage||next!==selected;
   if(expired)select(next);
   idleSlot=slot;
  }else if(!running.length&&(utility||inPage())&&idle>=(book?60000:idlePeriod)){
   const help=utility===4||['help','video'].includes(menu?.page);
   home();
   if(help){
    const pool=live?(read(0).active?0:-1):sim.bodies.findIndex(b=>!b.spa&&b.on);
    if(pool>=0)selected=pool;
   }
   expired=true;
  }
  dim=!running.length&&idle>=30000;
  return expired;
 }
 function beginInput(){
  const expired=step();
  noteInput();
  return !expired;
 }
 function interact(action){
  if(beginInput())action();
  update();
 }
 function select(k){
  home();
  if(k>=3)utility=k;else selected=k;
 }
 function turn(n){
  if(menu){
   const end=menu.page==='help'?helpEnd:menu.page==='About'?credits.length-4:menu.items.length-1;
   menu.pos=Math.max(0,Math.min(end,menu.pos+n));
   if(menu.page==='Rename')choosePreset();
  }else if(book)browseTurn(n);
  else if(edit!==null)edit=Math.min(104,Math.max(40,edit+n));
  else select(order[wrap(order.indexOf(view())+n,order.length)]);
  tick+=n*15;
  q('.rim').style.transform='rotate('+tick+'deg)';
 }
 function toggleLog(){if(book)book.list=!book.list}
 function changeTarget(){
  if(utility||inPage()||live||sim.loss(selected)||sim.paused(selected)||!sim.bodies[selected].on)return;
  edit=sim.bodies[selected].target;
 }
 function toggleJets(){if(!utility&&!inPage()&&!live)sim.toggleJets(selected)}
 function blower(){if(!utility&&!inPage()&&!live)sim.blow(selected)}
 function bind(selector,action){q(selector).onclick=()=>interact(action)}
 bind('.rename',startRename);
 bind('.browse',home);bind('.logMode',toggleLog);bind('.lightChoice',lightMenu);
 bind('.airButton',blower);bind('.targetEdit',changeTarget);
 bind('.left',()=>turn(-1));bind('.right',()=>turn(1));bind('.push',press);
 bind('.near',()=>{
  const b=sim.bodies[selected];
  if(b.therapy&&b.on&&!b.jets&&!b.jetsOff)sim.advance((b.jetStart-b.temp)/b.rate);
 });
 bind('.skip',()=>{
  const b=sim.bodies[selected];
  if(sim.phase(selected)==='warming')sim.advance((sim.limit(selected)-b.temp)/b.rate);
 });
 bind('.cold',()=>{
  if(live||sim.therapy<0)return;
  sim.coldEvening();select(sim.therapy);
 });
 bind('.linkTest',()=>{
  if(live||inPage()||utility)return;
  if(sim.loss(selected))sim.reconnect(selected);
  else sim.disconnect(selected);
 });
 bind('.advance',()=>{if(!live)sim.advance(1)});
 bind('.export-log',()=>{
  if(live)return;
  const anchor=document.createElement('a');
  anchor.href=URL.createObjectURL(new Blob([JSON.stringify(sim.events,null,2)],{type:'application/json'}));
  anchor.download='waterline-demo-events.json';anchor.click();
  setTimeout(()=>URL.revokeObjectURL(anchor.href),1000);
 });
 bind('.import-log',()=>{if(!live)q('.history-file').click()});
 q('.history-file').onchange=async e=>{
  const site=sim,file=e.target.files?.[0];
  e.target.value='';
  if(!file||live)return;
  let ok=false;
  try{
   if(file.size<=16*1024*1024){
    const text=await file.text();
    if(site!==sim||live)return;
    ok=site.history.import(text);
   }
  }catch{}
  q('.import-result').textContent=ok?'Estimates updated for this demo. Data stays in memory.':'Choose a Waterline heating CSV with usable readings, up to 16 MB.';
  update();
 };
 q('.pager').querySelectorAll('button').forEach(el=>el.onclick=()=>interact(()=>{if(!el.hidden)select(+el.dataset.viewId)}));
 q('.mode')?.querySelectorAll('button').forEach((el,k)=>el.onclick=()=>interact(()=>{live=!!k;home();refreshLayout();selected=order[0]}));
 q('.speed').onchange=e=>{step();speed=+e.target.value;noteInput();update()};
 q('.reset').onclick=()=>{
  try{
   for(const site of sites.values())localStorage.removeItem(journalKey(site));
   for(const id of Object.keys(DialSession.layouts))localStorage.removeItem(defaultsKey(id));
  }catch{}
  q('.import-result').textContent='';
  sim=new DialSession();sites.clear();sites.set(sim.installation,sim);installations.value=sim.installation;refreshLayout();noteInput();last=Date.now();
  speed=1;brightness=100;q('.speed').value='1';tick=0;q('.rim').style.transform='';select(2);update();
 };
 const knob=q('.device');
 let wheelAt=-Infinity;
 knob.addEventListener('wheel',e=>{
  e.preventDefault();
  if(!e.deltaY||performance.now()-wheelAt<75)return;
  wheelAt=performance.now();
  interact(()=>turn(Math.sign(e.deltaY)));
 },{passive:false});
 knob.onkeydown=e=>{
  if(e.ctrlKey||e.altKey||e.metaKey)return;
  const key=e.key.toLowerCase();
  const action={arrowright:()=>turn(1),arrowup:()=>turn(1),arrowleft:()=>turn(-1),arrowdown:()=>turn(-1),
   escape:home,t:changeTarget,l:lightMenu,j:toggleJets,a:blower}[key];
  if(!action)return;
  e.preventDefault();
  if(!e.repeat||key.startsWith('arrow'))interact(action);
 };
 function coords(e){
  const rect=canvas.getBoundingClientRect();
  const x=(e.clientX-rect.left)*240/rect.width-120,y=(e.clientY-rect.top)*240/rect.height-120;
  return {x,y,angle:Math.atan2(y,x),rim:Math.hypot(x,y)>120};
 }
 function tap(x,y){
  // Hit-test the visible page once. Each recognized tap returns immediately,
  // even if the control is disabled. Other glass acts as one display press.
  if(networkInfo()){
   if(menu.items.length===2){
    if(Math.abs(x)<=65&&Math.abs(y-15)<=15){menu.pos=0;return networkPress()}
    // Require deliberate selection for the network-changing action.
    if(Math.abs(x)<=65&&Math.abs(y-51)<=15)return;
   }else if(Math.abs(x)<=45&&Math.abs(y-(menu.page==='Phone setup'?75:67))<=16)return exitSetup();
   return press();
  }
  if(menu?.page==='help'){
   if(menu.pos<=1&&Math.abs(x)<=60&&Math.abs(y+120-helpY(1-menu.pos,menu.pos))<=15)return openPage('video');
   return press();
  }
  if(menu?.page==='video'||menu?.page==='About')return press();
  if(menu?.page==='Equipment'){
   if(sim.order.length>1&&Math.abs(y+55)<=14&&Math.abs(x)>=40&&Math.abs(x)<=89){
    selected=sim.order[wrap(sim.order.indexOf(selected)+Math.sign(x),sim.order.length)];
    return;
   }
   if(Math.abs(y-38)<=15){
    if(Math.abs(x+55)<=41)return startRename();
    if(Math.abs(x-43)<=53)return openPage('Heat to',heatOptions,sim.defaults[selected]-40);
   }
  }
  if(menu?.page==='Rename'){
   if(Math.abs(x)<=45&&Math.abs(y-67)<=15)return exitSetup();
   if(Math.abs(x)>70&&Math.abs(y+13)<24)return turn(Math.sign(x));
   return press();
  }
  if(book)return y>=75?home():toggleLog();
  if(menu||edit!==null){
   if(menu?.page==='Heat to'){
    if(Math.abs(x)<=43&&Math.abs(y-72)<=19)return openPage('Equipment');
    if(Math.abs(x)>58&&Math.abs(y+11)<24)return turn(Math.sign(x));
   }
   if(menu?.page!=='settings'&&Math.abs(x)<=43&&Math.abs(y-72)<=19)return home();
   if(edit!==null&&Math.abs(x)>58&&Math.abs(y+11)<24)return turn(Math.sign(x));
   if(menu?.page==='colors'&&Math.abs(x)>65&&Math.abs(y+11)<24)return turn(Math.sign(x));
   return press();
  }
  if(utility||live)return press();
  if(sim.loss(selected)){
   if(canCancel()&&Math.abs(x)<=57&&Math.abs(y-67)<=16)sim.cancelAuto(selected,'Auto jets cancelled');
   return;
  }
  const b=sim.bodies[selected],active=b.on&&!sim.paused(selected);
  if(active){
   if(Math.abs(y-48)<=17){
    if(b.spa&&Math.abs(x+39)<=35)return blower();
    if(Math.abs(x-(b.spa?38:0))<=(b.spa?39:44))return lightMenu();
   }
   if(b.therapy&&y>=-61&&y<=2&&(x< -50||(b.jets&&x>58)))return toggleJets();
   if(Math.abs(y+28)<=30&&Math.abs(x)<=57)return changeTarget();
  }else if(Math.abs(x)<=44&&Math.abs(y-67)<=18)return lightMenu();
  return press();
 }
 knob.onpointerdown=e=>{
  if(moving||e.button!==0)return;
  knob.focus({preventScroll:true});knob.setPointerCapture(e.pointerId);
  const cancel=!beginInput();
  moving={...coords(e),id:e.pointerId,start:idleSince,delta:0,cancel};
  update();
 };
 knob.onpointermove=e=>{
  if(!moving||moving.cancel||moving.id!==e.pointerId)return;
  const {x,y,angle}=coords(e);
  if(!moving.rim){
   if(Math.abs(y-moving.y)>22) moving.cancel=true;
   return;
  }
  const d=angle-moving.angle;
  moving.delta+=Math.atan2(Math.sin(d),Math.cos(d));moving.angle=angle;
  const n=Math.trunc(moving.delta/(Math.PI/8));
  if(n){moving.delta-=n*Math.PI/8;interact(()=>turn(n))}
 };
 function release(){moving=null}
 knob.onpointercancel=knob.onlostpointercapture=release;
 knob.onpointerup=e=>{
  if(moving?.id!==e.pointerId)return;
  const m=moving,{x,y,rim}=coords(e);release();
  if(m.rim||m.cancel||performance.now()-m.start>=15000)return;
  if(Math.abs(x-m.x)>34)return interact(()=>turn(x<m.x?1:-1));
  if(!rim&&Math.hypot(x-m.x,y-m.y)<14)interact(()=>tap(m.x,m.y));
 };
 function frame(t){
  if(!qRoot.hidden&&!document.hidden){
   if(t-nextUpdate>=500){step();finishNetworkCheck();update();nextUpdate=t}
   else if(t-lastFrame>40&&!inPage()&&!utility&&!reduced.matches&&(read(selected).phase==='warming'||read(selected).jets||read(selected).blower))draw(t);
   else return requestAnimationFrame(frame);
   lastFrame=t;
  }
  requestAnimationFrame(frame);
 }
 refreshLayout();
 const qRoot=document.querySelector('#knob');
 let nextUpdate=0,lastFrame=0;
 requestAnimationFrame(frame);
 return {sync(data){panels=data;step();finishNetworkCheck();if(book&&live)loadDays();update()}};
})();
