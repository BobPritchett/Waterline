// Isolated demo model. No I/O, timers, browser storage or controller commands.
// Bounded observations from uninterrupted heat runs. Independent of the
// synthetic heater, so imported estimates never affect actual control.
class HeatingHistory {
 constructor(){
  this.rates=[];this.peaks=[];this.runs={};
 }
 add(list,item){
  list.push(item);if(list.length>512)list.shift();
 }
 observe(key,minute,temp,air,target,demand){
  let r=this.runs[key];
  const legacy=target==null,valid=Number.isFinite(temp)&&Number.isFinite(air);
  if(valid&&!legacy&&r&&target===r.target&&minute>r.minute&&minute-r.minute<=2&&
     temp>=target&&temp<=target+2&&temp-r.initial>=2){
   r.minute=minute;
   if(++r.hits>=2){
    if(r.vote)this.peaks=this.peaks.filter(p=>p!==r.vote);
    this.add(this.peaks,{key,air,peak:target,reached:true});
    delete this.runs[key];
   }
   return;
  }
  if(!valid||(!legacy&&(demand!==true||temp>=target))){
   delete this.runs[key];return;
  }
  if(!r||minute-r.minute>2||minute<=r.minute||target!==r.target||temp<r.peak-1.5){
   const prior=this.runs.filtration;
   const carry=key==='therapy'&&!legacy&&prior&&!prior.vote&&prior.target===target&&
    minute>prior.minute&&minute-prior.minute<=2&&Math.abs(prior.peak-temp)<=2;
   r=this.runs[key]={start:minute,minute,target,initial:carry?prior.initial:temp,
    anchor:temp,from:minute,points:[],peak:temp,at:minute,matches:0};
  }
  r.minute=minute;r.hits=0;
  r.points.push([minute,temp]);
  if(r.points.length>16)r.points.shift();
  const dt=minute-r.from,rise=temp-r.anchor,rate=dt?rise/dt:0;
  if(rate>1.8){
   r.initial=r.anchor=temp;r.from=minute;
  }else if(dt>=3&&rise>=2&&(Math.floor(temp/5)!==Math.floor(r.anchor/5)||dt>=12)){
   if(!legacy||(rise>=3&&rate>=.2))this.add(this.rates,{key,air,water:(temp+r.anchor)/2,rate,legacy});
   r.anchor=temp;r.from=minute;
  }else if(dt>60&&rise<2){
   r.anchor=temp;r.from=minute;
  }
  if(temp>r.peak){r.peak=temp;r.at=minute;r.matches=0}
  if(temp>=r.peak-.25)r.matches++;
  if(r.peak-r.initial>=(legacy?8:3)&&r.matches>=3&&minute-r.at>=8&&
     r.peak>=(legacy?95:target-4)){
   if(!r.vote){r.vote={};this.add(this.peaks,r.vote)}
   Object.assign(r.vote,{key,air,peak:r.peak,legacy});
  }
 }
 static median(data){
  data.sort((a,b)=>a.value-b.value);
  let remaining=data.reduce((sum,x)=>sum+x.weight,0)/2;
  return data.find(x=>(remaining-=x.weight)<=0)?.value;
 }
 ceiling(key,air,cold,target){
  const separate=['filtration','therapy'];
  const matches=this.peaks.filter(x=>(x.key===key||(separate.includes(key)&&separate.includes(x.key)))&&
   Math.abs(x.air-air)<=10&&x.peak>=target-4&&(!x.reached||x.peak>=target));
  const hit=matches.map(x=>!!x.reached).lastIndexOf(true);
  if(hit>=0&&matches.slice(hit+1).filter(x=>x.peak<target).length<2)return target;
  if(matches.length<2)return cold&&separate.includes(key)?101:Infinity;
  return HeatingHistory.median(matches.map(x=>({value:x.peak,weight:(x.legacy?1:3)/(1+Math.abs(x.air-air)/10)})));
 }
 forecast(key,air,temp,target,fallback,cold){
  const goal=Math.min(target,this.ceiling(key,air,cold,target));
  const r=this.runs[key],points=r?.points;
  const delta=points?.length>1?r.minute-points[0][0]:0;
  const live=delta>0?(points.at(-1)[1]-points[0][1])/delta:0;
  const mix=delta>=5&&live>0&&live<2?Math.min(.75,(r.minute-r.start)/20):0;
  let minutes=0;
  for(let t=temp;t<goal;){
   const band=Math.floor(t/5)*5,next=Math.min(goal,band+5);
   const nearby=[];
   for(const x of this.rates){
    const dw=Math.floor(x.water/5)-band/5,da=Math.floor(x.air/10)-Math.floor(air/10);
    if(x.key===key&&Math.abs(dw)<=2&&Math.abs(da)<=2)
     nearby.push({value:x.rate,weight:(x.legacy?1:3)/((1+4*dw*dw)*(1+da*da))});
   }
   const estimate=HeatingHistory.median(nearby);
   const prior=cold&&['filtration','therapy'].includes(key)?
    [0.75,0.74,0.70,0.68,0.62,0.5][Math.max(0,Math.min(5,band/5-15))]:fallback;
   minutes+=(next-t)/((estimate??prior)*(1-mix)+live*mix);
   t=next;
  }
  return {goal,minutes};
 }
 import(text){
  const lines=text.trim().split(/\r?\n/);
  if(lines.shift()?.replace(/^\uFEFF/,'')!=='utc_minute,mode,water_f,air_f,target_f,demand')return false;
  const source=new HeatingHistory();
  for(const line of lines){
   const [time,key,water,air,target,demand]=line.split(',');
   if(!['pool','spa','filtration','therapy'].includes(key)||!time||!water||!air||
      !Number.isSafeInteger(+time)||!(+water>=32&&+water<=120)||!(+air>=-50&&+air<=150))continue;
   source.observe(key,+time,+water,+air,target?+target:null,demand==='0'?false:demand==='1'?true:null);
  }
  if(!source.rates.length&&!source.peaks.length)return false;
  this.rates=source.rates;this.peaks=source.peaks;this.runs={};
  return true;
 }
}

// Time is in simulated minutes. Pool and Pool Spa share one source.
class DialSession {
 // A controller's wiring determines the behavior. Names are local display aliases.
 // Simulated SYSTEM.PROPNAME values, independent of the BODY.SNAME labels.
 static layouts={
  home:{label:'Pool + two spas (default)',panels:{
   A:{kind:'shared',PROPNAME:'Pool'},B:{kind:'therapy',PROPNAME:'Master spa'}}},
  shared:{label:'Pool + attached spa',panels:{A:{kind:'shared',PROPNAME:'Garden pool'}}},
  pool:{label:'Pool only',panels:{A:{kind:'pool',PROPNAME:'Courtyard pool'}}},
  spa:{label:'Standalone spa',panels:{B:{kind:'therapy',PROPNAME:'Cedar spa'}}},
  estate:{label:'Two pools + attached spa',panels:{
   A:{kind:'shared',PROPNAME:'Main pool'},B:{kind:'pool',PROPNAME:'Lap pool'}}}
 };
 static cleanName(value){
  const text=String(value??'');
  return /[^\x20-\x7e]/.test(text)?'':text.trim().replace(/ +/g,' ');
 }
 static dialName(property,role,used){
  const title=DialSession.cleanName(property).replace(/(^| )[a-z]/g,c=>c.toUpperCase());
  const base=role==='attached'?'Pool Spa':role==='therapy'?'Spa':'Pool';
  let name=title&&role==='attached'?title+' Spa':title;
  if(!name||name.length>16||used.has(name.toUpperCase()))name=base;
  for(let n=2;used.has(name.toUpperCase());n++)name=base+' '+n;
  used.add(name.toUpperCase());
  return name;
 }
 static presets={
  pool:['Pool','Main Pool','Front Pool','Rear Pool','Guest Pool','Lap Pool','Indoor Pool','Outdoor Pool'],
  spa:['Spa','Pool Spa','Master Spa','Primary Spa','Front Spa','Rear Spa','Guest Spa','Indoor Spa','Outdoor Spa']
 };
 constructor(start=Date.now(),colors=[],installation='home'){
  this.now=0;
  this.installation=installation;
  const layout=DialSession.layouts[installation];
  this.bodies=[];
  const used=new Set(['SETTINGS','HELP']);
  this.controllers=Object.entries(layout.panels).map(([id,{kind,PROPNAME}],index)=>{
   const roles=kind==='shared'?['pool','attached']:[kind];
   const ids=roles.map(role=>{
    const i=this.bodies.length;
    const spa=role!=='pool',therapy=role==='therapy';
    const name=DialSession.dialName(PROPNAME,role,used);
    const color=colors[i]??(therapy?'White':'Blue');
    // Simulated BODY.SNAME values remain separate from editable dial names.
    const panelNames=therapy?['Filtration','Therapy']:[spa?'Spa':index?'Lap Pool':'Pool'];
    this.bodies.push({name,defaultName:name,panelNames,role,spa,therapy,controller:index,temp:therapy?95:spa?94:index?82:86,
     target:spa?104:89,originalLight:color,light:color,on:false,jets:false,jetsOff:false,airRequested:false,
     get blower(){return this.jets&&this.airRequested},
     get jetStart(){return this.target-4},
     rate:therapy?0.42:spa?0.36:0.03});
    return i;
   });
   return {id,kind,ids,propertyName:PROPNAME,
    type:{shared:'Pool + attached spa',therapy:'Standalone spa',pool:'Pool only'}[kind]};
  });
  this.defaults=this.bodies.map(b=>b.target);
  this.order=this.bodies.map((_,i)=>i).reverse();
  this.therapy=this.bodies.findIndex(b=>b.therapy);
  this.history=new HeatingHistory();
  if(installation==='home'&&DialSession.heatingSeed){
   this.history.rates=DialSession.heatingSeed.rates.slice();
   this.history.peaks=DialSession.heatingSeed.peaks.slice();
  }
  this.cold=false;
  this.events=[];
  // Three days of clearly labelled synthetic history for trying the wheel.
  this.startMinute=Math.floor(start/60000);
  this.event('Demo started');
  // A schedule can circulate water without a manual heat request.
  this.master={filtrationHeat:false,therapyHeat:false,scheduled:true};
  // Fictional profiles stand in for phone provisioning. No secrets or I/O.
  this.networks=[
   {name:'Home',joined:true,ids:['A','B']},
   {name:'Garden',joined:true,ids:['A','B']},
   {name:'Terrace',joined:true,ids:['A']},
   {name:'Studio',joined:true,ids:['B']},
   {name:'Guest',joined:true,ids:[]},
   {name:'Cabin',joined:false,ids:[]}
  ];
  this.savedNetwork=this.networks[0];
  this.samples=[];
  for(let j=-3*1440;j<0;j++){
   const cycle=2*Math.PI*j/1440;
   this.samples.push([this.startMinute+j,Math.round(70+8*Math.sin(cycle)),
    ...this.bodies.map(b=>Math.round(b.temp+(b.therapy?7:b.spa?6:3)*Math.sin(cycle*(b.spa?2:1))))]);
  }
  this.record();
 }
 get names(){return this.bodies.map(b=>b.name)}
 setDefault(i,value){
  const body=this.bodies[i];
  if(!body||!Number.isInteger(value)||value<40||value>104)return false;
  this.defaults[i]=value;
  // Active and paused sessions keep their own setpoints until the next start.
  if(!body.on)body.target=value;
  return true;
 }
 get air(){return this.cold?40:Math.round(70+8*Math.sin(2*Math.PI*this.now/1440))}
 mode(i){
  const b=this.bodies[i];
  return b.therapy?(b.jets?'therapy':'filtration'):b.spa?'spa':this.controllers[b.controller].id==='A'?'pool':'pool2';
 }
 event(event,i=null){
  const b=this.bodies[i];
  this.events.push({time:Math.round((this.startMinute+this.now)*60),event,mode:b?this.mode(i):null,
   water:b?Math.floor(b.temp):null,air:this.air,target:b?.target??null,heat:b?.on??null,
   jets:b?.jets??null,blower:b?.blower??null});
  if(this.events.length>256)this.events.shift();
 }
 forecast(i){
  const b=this.bodies[i];
  return this.history.forecast(this.mode(i),this.air,b.temp,b.target,b.rate,this.cold);
 }
 coldEvening(){
  const i=this.therapy,b=this.bodies[i];
  if(!b||b.on||this.loss(i))return;
  this.cold=true;
  b.temp=78;b.rate=.7;
  this.event('Cold evening',i);
 }
 limit(i){
  const b=this.bodies[i];
  return this.cold&&b.therapy?Math.min(b.target,101):b.target;
 }
 loss(i){return this.controllers[this.bodies[i].controller].loss}
 disconnect(i){
  const b=this.bodies[i],c=this.controllers[b.controller];
  if(c.loss)return;
  c.loss={since:this.now,readings:{}};
  for(const j of c.ids){
   const v=this.bodies[j];
   c.loss.readings[j]={...v,phase:this.phase(j),forecast:this.forecast(j)};
   delete this.history.runs[this.mode(j)];
   if(v.therapy&&v.airRequested&&!v.jets){
    v.airRequested=false;
    this.event('Air queue cancelled',j);
   }
  }
  this.event('Reply timeout',i);
 }
 connection(i){
  const gap=this.loss(i);
  if(!gap)return null;
  const seconds=Math.floor((this.now-gap.since)*60+1e-6);
  return {seconds,label:seconds<30?'':seconds<90?'Updating…':seconds<180?'Reconnecting…':'Connection lost'};
 }
 cancelAuto(i,reason){
  const b=this.bodies[i];
  if(!b.therapy||!b.on||b.jets||b.jetsOff)return;
  b.jetsOff=true;b.airRequested=false;
  this.event(reason,i);
 }
 reconnect(i){
  const b=this.bodies[i],c=this.controllers[b.controller],gap=c.loss;
  if(!gap)return;
  const prev=gap.readings[i];
  if(this.now-gap.since>=5||prev.target!==b.target||prev.on!==b.on||prev.jets!==b.jets||
      (b.therapy&&!this.master.filtrationHeat))this.cancelAuto(i,'Auto jets cancelled');
  delete c.loss;
  this.event('Verified reading',i);
  this.checkJets(i);
 }
 discover(candidate){
  if(!this.networks.includes(candidate)||!candidate.joined)return [];
  return this.controllers.filter(panel=>candidate.ids.includes(panel.id));
 }
 confirm(candidate,labels){
  if(this.discover(candidate).length!==this.controllers.length)return 'Check every controller before saving.';
  const error=this.rename(labels);
  if(!error)this.savedNetwork=candidate;
  return error;
 }
 rename(labels){
  if(!Array.isArray(labels)||labels.length!==this.bodies.length)return 'Name each pool and spa.';
  const names=labels.map(DialSession.cleanName);
  if(names.some(s=>!s||s.length>16))return 'Use 1 to 16 printable ASCII characters per name.';
  const keys=names.map(s=>s.toUpperCase());
  if(new Set([...keys,'SETTINGS','HELP']).size!==keys.length+2)return 'Use a different name for each dial, including Settings and Help.';
  names.forEach((name,i)=>this.bodies[i].name=name);
  return '';
 }
 get masterMode(){
  const b=this.bodies[this.therapy];
  if(!b)return 'Unavailable';
  return b.on?(b.jets?'Therapy':'Filtration'):this.master.scheduled?'Scheduled filter':'Idle';
 }
 setColor(i,color){
  if(this.loss(i))return;
  const b=this.bodies[i];
  b.light=color||b.originalLight;
  this.event('Light '+b.light,i);
 }
 record(){
  const minute=this.startMinute+Math.floor(this.now);
  const air=this.air;
  this.samples.push([minute,air,...this.bodies.map((b,i)=>{
   if(this.loss(i))return null;
   const temp=Math.floor(b.temp+1e-7);
   this.history.observe(this.mode(i),minute,temp,air,b.target,this.phase(i)==='warming');
   if(minute%15===0)this.event('Sample',i);
   return temp;
  })]);
  if(this.samples.length>10080)this.samples.splice(0,1440);
 }
 attachedSpa(i){
  const b=this.bodies[i];
  return this.controllers[b.controller].ids.find(j=>this.bodies[j].role==='attached');
 }
 paused(i){return !this.bodies[i].spa&&!!this.bodies[this.attachedSpa(i)]?.on}
 phase(i){
  const b=this.bodies[i];
  if(this.paused(i))return 'paused';
  return !b.on?'off':b.temp>=b.target?'ready':'warming';
 }
 clearSpa(b){
  b.jets=b.jetsOff=b.airRequested=false;
 }
 toggleJets(i){
  const b=this.bodies[i];
  if(this.loss(i)||!b.therapy||!b.on)return;
  b.jets=!b.jets;
  if(b.jets)this.master.therapyHeat=true;
  else b.airRequested=false;
  // A deliberate stop always wins over a previously armed automatic start.
  b.jetsOff=!b.jets;
  this.event(b.jets?'Jets on':'Jets off',i);
 }
 checkJets(i){
  const b=this.bodies[i];
  if(!this.loss(i)&&b.therapy&&b.on&&!b.jets&&!b.jetsOff&&b.temp>=b.jetStart-1e-8){
   b.jets=true;this.master.therapyHeat=true;
   this.event('Auto jets started',i);
  }
 }
 toggle(i){
  const b=this.bodies[i];
  if(this.loss(i)||this.paused(i))return;
  delete this.history.runs[this.mode(i)];
  b.on=!b.on;
  b.target=this.defaults[i];
  this.clearSpa(b);
  this.event(b.on?'Start':'Stop',i);
  if(b.therapy){
   this.master.filtrationHeat=b.on;
   this.master.therapyHeat=false;
   if(b.on){this.event('Auto jets armed',i);this.checkJets(i)}
  }else if(b.spa)b.jets=b.on;
 }
 blow(i){
  const b=this.bodies[i];
  // Demo flow starts with the jets. The only wait is for automatic Therapy.
  if(this.loss(i)||!b.spa||!b.on||(!b.jets&&(!b.therapy||b.jetsOff)))return;
  b.airRequested=!b.airRequested;
  this.event(b.blower?'Air on':b.airRequested?'Air queued':'Air off',i);
 }
 adjust(i,value){
  if(this.loss(i)||!this.bodies[i].on||this.paused(i)||!Number.isFinite(value))return;
  const b=this.bodies[i];
  b.target=Math.min(104,Math.max(40,Math.round(value)));
  this.event('Target changed',i);
  this.checkJets(i);
 }
 advance(minutes){
  if(!Number.isFinite(minutes)||minutes<=0)return;
  const finish=this.now+minutes;
  // Bound work after a long-suspended tab. No automatic session cutoff.
  if(minutes>20160){
   this.advance(10080);
   this.now=Math.floor(finish)-10079;
   this.samples=[];this.record();
  }
  while(this.now<finish){
   let next=Math.min(finish,Math.floor(this.now)+1);
   this.bodies.forEach((b,i)=>{
    if(b.therapy&&b.on&&!b.jets&&!b.jetsOff&&!this.loss(i)&&b.temp<b.jetStart-1e-8)next=Math.min(next,this.now+(b.jetStart-b.temp)/b.rate);
    if(this.phase(i)==='warming'&&this.limit(i)>b.temp)next=Math.min(next,this.now+(this.limit(i)-b.temp)/b.rate);
   });
   const dt=next-this.now;
   this.bodies.forEach((b,i)=>{
    if(this.phase(i)==='off'){
     const ambient=b.therapy?82:b.spa?80:78;
     if(b.temp>ambient)b.temp=Math.max(ambient,b.temp-dt*(b.spa?0.04:0.01));
    }
    // On a reduced setpoint the water cools passively before maintenance.
    if(this.phase(i)==='ready'&&b.temp>b.target)b.temp=Math.max(b.target,b.temp-dt*(b.spa?0.04:0.01));
    if(this.phase(i)==='warming'&&this.limit(i)>b.temp){
     b.temp+=dt*b.rate;
     if(b.temp>=this.limit(i)-1e-8)b.temp=this.limit(i);
    }
   });
   this.now=next;
   if(Number.isInteger(next))this.record();
   if(this.therapy>=0){
    if(this.connection(this.therapy)?.seconds>=300)this.cancelAuto(this.therapy,'Auto jets expired');
    this.checkJets(this.therapy);
   }
  }
 }
}
if(typeof module!=='undefined')module.exports=DialSession;
