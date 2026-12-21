// Isolated demo model. No I/O, timers, browser storage or controller commands.
// Time is in simulated minutes. Pool and Pool Spa share one source.
class DialSession {
 constructor(start=Date.now(),colors=['Blue','Blue','White']){
  this.now=0;
  this.names=['Pool','Pool Spa','Master Spa'];
  this.defaults=[89,104,104];
  this.bodies=this.names.map((name,i)=>({name,temp:[86,94,95][i],target:this.defaults[i],
   originalLight:colors[i],light:colors[i],on:i===0, jets:false,jetsOff:false,airRequested:false,
   get blower(){return this.jets&&this.airRequested},
   get jetStart(){return this.target-2},
   end:null,rate:[0.03,0.36,0.42][i]}));
  this.events=[];
  // Three days of clearly labelled synthetic history for trying the wheel.
  this.startMinute=Math.floor(start/60000);
  this.resets=0;
  this.nextReset=this.nextThree();
  this.samples=[];
  for(let j=-3*1440;j<0;j++){
   const cycle=2*Math.PI*j/1440;
   this.samples.push([this.startMinute+j,Math.round(70+8*Math.sin(cycle)),
    Math.round(86+3*Math.sin(cycle)),Math.round(94+6*Math.sin(cycle*2)),
    Math.round(95+7*Math.sin(cycle*2))]);
  }
  this.record();
  this.log('Pool heat enabled');
 }
 nextThree(){
  const now=(this.startMinute+this.now)*60000;
  const d=new Date(now);
  d.setHours(3,0,0,0);
  if(d.getTime()<=now)d.setDate(d.getDate()+1);
  return d.getTime()/60000-this.startMinute;
 }
 setColor(i,color){
  const b=this.bodies[i];
  b.light=color||b.originalLight;
  this.log(b.name+' light · '+b.light);
 }
 resetOverrides(){
  // Preserve observations and sensor readings. Only the overrides expire.
  this.bodies.forEach((b,i)=>{
   b.on=i===0; this.clearSpa(b);
   b.target=this.defaults[i]; b.light=b.originalLight;
  });
  this.resets++;
  this.nextReset=this.nextThree();
  this.log('3 AM · original lights and pool settings restored');
 }
 record(){
  const minute=this.startMinute+Math.floor(this.now);
  const air=Math.round(70+8*Math.sin(2*Math.PI*this.now/1440));
  this.samples.push([minute,air,...this.bodies.map(b=>Math.floor(b.temp+1e-7))]);
  if(this.samples.length>10080)this.samples.splice(0,1440);
 }
 log(text){
  this.events.unshift({minute:Math.floor(this.now),text});
  this.events.length=Math.min(6,this.events.length);
 }
 paused(i){return i===0&&this.bodies[1].on}
 phase(i){
  const b=this.bodies[i];
  if(this.paused(i))return 'paused';
  return !b.on?'off':b.temp>=b.target?'ready':'warming';
 }
 clearSpa(b){
  b.jets=b.jetsOff=b.airRequested=false;
  b.end=null;
 }
 toggleJets(i){
  const b=this.bodies[i];
  if(!i||!b.on)return;
  b.jets=!b.jets;
  // Cancel an early start back to automatic. At the threshold, respect manual off.
  b.jetsOff=!b.jets&&b.temp>=b.jetStart-1e-8;
  this.log(b.name+' · '+(b.jets?(b.blower?'jets and air on':'jets on'):b.jetsOff?'jets off':'jets back to automatic'));
 }
 checkJets(i){
  const b=this.bodies[i];
  if(i&&b.on&&!b.jets&&!b.jetsOff&&b.temp>=b.jetStart-1e-8){
   b.jets=true;
   this.log(b.name+(b.blower?' · jets and air on at ':' · jets on at ')+Math.floor(b.temp+1e-7)+'°');
  }
 }
 toggle(i,timeout=false){
  const b=this.bodies[i];
  if(this.paused(i))return;
  b.on=!b.on;
  if(b.on){
   b.end=i?this.now+120:null;
   this.log(i===1?'Pool Spa on · pool paused':b.name+' heat enabled');
   this.checkJets(i);
  }else{
   this.clearSpa(b);b.target=this.defaults[i];
   this.log(b.name+(timeout?' timed out':' off')+(i===1?' · pool restored':''));
  }
 }
 blow(i){
  const b=this.bodies[i];
  if(!i||!b.on)return;
  b.airRequested=!b.airRequested;
  this.log(b.name+' · air '+(b.blower?'on':b.airRequested?'queued for jets':'off'));
 }
 adjust(i,value){
  if(this.paused(i)||!Number.isFinite(value))return;
  const b=this.bodies[i];
  b.target=Math.min(104,Math.max(40,Math.round(value)));
  this.log(b.name+' target · '+b.target+'°F');
  this.checkJets(i);
 }
 advance(minutes){
  if(!Number.isFinite(minutes)||minutes<=0)return;
  const finish=this.now+minutes;
  if(minutes>10200){this.advance(180);this.now=Math.floor(finish)-10079;
   if(this.now>=this.nextReset)this.resetOverrides();
   this.samples=[];this.record()}
  // Split long time jumps at every target and shutoff, for both spas.
  while(this.now<finish){
   let next=Math.min(finish,Math.floor(this.now)+1);
   this.bodies.forEach((b,i)=>{
    if(b.end!==null)next=Math.min(next,b.end);
    if(i&&b.on&&!b.jets&&!b.jetsOff&&b.temp<b.jetStart)next=Math.min(next,this.now+(b.jetStart-b.temp)/b.rate);
    if(this.phase(i)==='warming')next=Math.min(next,this.now+(b.target-b.temp)/b.rate);
   });
   const dt=next-this.now;
   this.bodies.forEach((b,i)=>{
    // On a reduced setpoint the water cools passively before maintenance.
    if(this.phase(i)==='ready'&&b.temp>b.target)b.temp=Math.max(b.target,b.temp-dt*(i?0.04:0.01));
    if(this.phase(i)==='warming'){
     b.temp+=dt*b.rate;
     if(b.temp>=b.target-1e-8)b.temp=b.target;
    }
   });
   this.now=next;
   if(this.now>=this.nextReset)this.resetOverrides();
   if(Number.isInteger(next))this.record();
   this.bodies.forEach((b,i)=>{
    if(b.end!==null&&this.now>=b.end)this.toggle(i,true);
    else this.checkJets(i);
   });
  }
 }
}
if(typeof module!=='undefined')module.exports=DialSession;
