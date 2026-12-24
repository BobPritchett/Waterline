// Isolated demo model. No I/O, timers, browser storage or controller commands.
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
  // Three days of clearly labelled synthetic history for trying the wheel.
  this.startMinute=Math.floor(start/60000);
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
  const b=this.bodies[i];
  b.light=color||b.originalLight;
 }
 record(){
  const minute=this.startMinute+Math.floor(this.now);
  const air=Math.round(70+8*Math.sin(2*Math.PI*this.now/1440));
  this.samples.push([minute,air,...this.bodies.map(b=>Math.floor(b.temp+1e-7))]);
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
  if(!b.therapy||!b.on)return;
  b.jets=!b.jets;
  if(b.jets)this.master.therapyHeat=true;
  else b.airRequested=false;
  // Cancel an early start back to automatic. At the threshold, respect manual off.
  b.jetsOff=!b.jets&&b.temp>=b.jetStart-1e-8;
 }
 checkJets(i){
  const b=this.bodies[i];
  if(b.therapy&&b.on&&!b.jets&&!b.jetsOff&&b.temp>=b.jetStart-1e-8){
   b.jets=true;this.master.therapyHeat=true;
  }
 }
 toggle(i){
  const b=this.bodies[i];
  if(this.paused(i))return;
  b.on=!b.on;
  b.target=this.defaults[i];
  this.clearSpa(b);
  if(b.therapy){
   this.master.filtrationHeat=b.on;
   this.master.therapyHeat=false;
   if(b.on)this.checkJets(i);
  }else if(b.spa)b.jets=b.on;
 }
 blow(i){
  const b=this.bodies[i];
  // Demo flow starts with the jets. The only wait is for automatic Therapy.
  if(!b.spa||!b.on||(!b.jets&&(!b.therapy||b.jetsOff)))return;
  b.airRequested=!b.airRequested;
 }
 adjust(i,value){
  if(!this.bodies[i].on||this.paused(i)||!Number.isFinite(value))return;
  const b=this.bodies[i];
  b.target=Math.min(104,Math.max(40,Math.round(value)));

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
    if(b.therapy&&b.on&&!b.jets&&!b.jetsOff&&b.temp<b.jetStart)next=Math.min(next,this.now+(b.jetStart-b.temp)/b.rate);
    if(this.phase(i)==='warming')next=Math.min(next,this.now+(b.target-b.temp)/b.rate);
   });
   const dt=next-this.now;
   this.bodies.forEach((b,i)=>{
    if(this.phase(i)==='off'){
     const ambient=b.therapy?82:b.spa?80:78;
     if(b.temp>ambient)b.temp=Math.max(ambient,b.temp-dt*(b.spa?0.04:0.01));
    }
    // On a reduced setpoint the water cools passively before maintenance.
    if(this.phase(i)==='ready'&&b.temp>b.target)b.temp=Math.max(b.target,b.temp-dt*(b.spa?0.04:0.01));
    if(this.phase(i)==='warming'){
     b.temp+=dt*b.rate;
     if(b.temp>=b.target-1e-8)b.temp=b.target;
    }
   });
   this.now=next;
   if(Number.isInteger(next))this.record();
   if(this.therapy>=0)this.checkJets(this.therapy);
  }
 }
}
if(typeof module!=='undefined')module.exports=DialSession;
