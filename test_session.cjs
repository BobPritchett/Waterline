const assert=require('node:assert/strict');
const Session=require('./session.js');
const fresh=()=>new Session(new Date(2026,4,1,2,30).getTime());
const sim=fresh();
const [pool,spa,master]=sim.bodies;

assert.deepEqual([0,1,2].map(i=>sim.phase(i)),['off','off','off']);
sim.blow(2);
sim.toggleJets(2);
sim.adjust(2,90);
assert.equal(master.target,104);
assert(!master.airRequested&&!master.jets);
sim.toggle(2);
assert.equal(sim.masterMode,'Filtration');
assert(sim.master.filtrationHeat&&!sim.master.therapyHeat);
assert.equal(master.jetStart,100);
sim.blow(2);
assert(master.airRequested&&!master.blower);
sim.advance((master.jetStart-master.temp)/master.rate-0.01);
assert(!master.jets);
sim.advance(0.01);
assert(master.jets&&master.blower);
assert.equal(sim.masterMode,'Therapy');
assert(sim.master.therapyHeat);
sim.advance(20);
assert.equal(sim.phase(2),'ready');
sim.toggleJets(2);
sim.advance(5);
assert(master.jetsOff&&!master.blower&&!master.airRequested);
sim.blow(2);
assert(!master.airRequested,'Air must not wait for a manual restart');
sim.toggleJets(2);
assert(master.jets&&!master.blower);
sim.blow(2);
assert(master.jets&&master.blower);
sim.toggle(2);
assert(!master.on&&!master.jets&&!master.airRequested&&!master.blower&&!master.jetsOff);
assert(!sim.master.filtrationHeat&&!sim.master.therapyHeat);
assert.equal(sim.masterMode,'Scheduled filter');
sim.toggle(2);
assert(master.jets,'Already warm water starts jets immediately');
sim.toggle(2);
sim.advance(30);
assert(master.temp<104);
sim.master.scheduled=false;
sim.toggle(2);sim.toggle(2);
assert.equal(sim.masterMode,'Idle');

const early=fresh(),b=early.bodies[2];
early.toggle(2);
early.blow(2);early.blow(2);
assert(!b.airRequested);
early.toggleJets(2);assert(b.jets&&!b.blower);
early.blow(2);assert(b.blower);
early.toggleJets(2);assert(!b.jets&&!b.blower&&!b.jetsOff&&!b.airRequested);
early.blow(2);assert(b.airRequested&&!b.blower);
early.adjust(2,100);assert(!b.jets);
early.adjust(2,99);assert(b.jets&&b.blower);
early.adjust(2,85);assert.equal(early.phase(2),'ready');
early.advance(10);assert(b.temp>85&&b.temp<95);
early.toggle(2);
assert.equal(b.target,104);
assert(!b.jets&&!b.airRequested&&!b.blower);

sim.toggle(0);sim.adjust(0,90);
const before=pool.temp;
sim.toggle(1);
assert.equal(sim.phase(0),'paused');
assert(spa.jets);
sim.toggleJets(1);assert(spa.jets);
sim.blow(1);assert(spa.blower);
sim.toggle(0);sim.adjust(0,80);
sim.advance(10);
assert.equal(pool.temp,before);
assert.equal(spa.target,104);
sim.toggle(2);sim.advance(180);
assert(spa.jets&&spa.blower&&master.jets);
sim.toggle(1);
assert(!spa.jets&&!spa.airRequested&&!spa.blower);
assert.equal(pool.target,90);
assert.equal(sim.phase(0),'warming');
assert(master.jets);
sim.toggle(0);
assert.equal(pool.target,89);
sim.toggle(1);sim.toggle(1);
assert(!pool.on);

const hold=fresh();
hold.toggle(0);
hold.adjust(0,85);assert.equal(hold.phase(0),'ready');
hold.advance(200);assert.equal(hold.bodies[0].temp,85);
hold.bodies[0].temp=84;assert.equal(hold.phase(0),'warming');
hold.adjust(0,5);assert.equal(hold.bodies[0].target,40);
hold.adjust(0,200);assert.equal(hold.bodies[0].target,104);
assert.equal(hold.samples.length,3*1440+201);
hold.setColor(2,'Off');
hold.setColor(0,'Party');
hold.advance(1440);
assert.equal(hold.bodies[2].light,'Off');
assert.equal(hold.bodies[0].light,'Party');
hold.setColor(2,null);assert.equal(hold.bodies[2].light,'White');
hold.advance(25000);assert(hold.samples.length<=10080);
// Wi-Fi verification depends on the controllers paired with this installation.
for(const [id,labels,working] of [
 ['home',['Pool','Pool Spa','Master Spa'],['Home','Garden']],
 ['shared',['Garden Pool','Garden Pool Spa'],['Home','Garden','Terrace']],
 ['pool',['Courtyard Pool'],['Home','Garden','Terrace']],
 ['spa',['Cedar Spa'],['Home','Garden','Studio']],
 ['estate',['Main Pool','Main Pool Spa','Lap Pool'],['Home','Garden']]
]){
 const site=new Session(0,[],id);
 assert.deepEqual(site.names,labels);
 for(const candidate of site.networks){
  const prior=site.savedNetwork;
  const ok=working.includes(candidate.name);
  assert.equal(site.confirm(candidate,labels)==='',ok);
  assert.equal(site.savedNetwork,ok?candidate:prior);
 }
 assert(site.confirm({...site.networks[0]},labels));
 for(const bad of ['','   ','HELP','Settings','Over sixteen characters','Été Spa ☀','Pool\tA','Spa\x7f','\u00a0Spa']){
  assert(site.confirm(site.networks[0],[bad,...labels.slice(1)]));
  assert.deepEqual(site.names,labels);
 }
}
const estate=new Session(0,[],'estate');
assert(estate.confirm(estate.networks[1],['Main Pool','Spa',' main   pool ']));
assert.equal(estate.savedNetwork.name,'Home');
assert.equal(estate.confirm(estate.networks[1],['North Pool','Master Spa','South Pool']),'');
estate.toggle(0);estate.toggle(2);estate.toggle(1);estate.advance(10);
assert(estate.bodies[1].jets,'Renaming the attached spa does not change its plumbing');
assert.equal(estate.phase(0),'paused');
assert.equal(estate.phase(2),'warming');
assert(!estate.bodies[2].jets);
const used=new Set(['SETTINGS','HELP']);
assert.equal(Session.dialName('  west   pool ','pool',used),'West Pool');
assert.equal(Session.dialName('west pool','attached',used),'West Pool Spa');
assert.equal(Session.dialName('','pool',used),'Pool');
assert.equal(Session.dialName('Pool','pool',used),'Pool 2');
assert.equal(Session.dialName('Help','therapy',used),'Spa');
assert.equal(Session.dialName('A very long property name','attached',used),'Pool Spa');
assert.equal(Session.dialName('Été','therapy',used),'Spa 2');
const renamed=fresh();
assert.deepEqual(renamed.controllers.map(p=>p.propertyName),['Pool','Master spa']);
assert.equal(renamed.confirm(renamed.networks[1],renamed.names),'');
const saved=renamed.savedNetwork,original=renamed.bodies.map(b=>b.panelNames.slice());
renamed.toggle(2);
assert.equal(renamed.rename(['Back Pool','Garden Spa','Primary Spa']),'');
assert.equal(renamed.savedNetwork,saved);
assert.deepEqual(renamed.controllers.map(p=>p.propertyName),['Pool','Master spa']);
assert.deepEqual(renamed.bodies.map(b=>b.defaultName),['Pool','Pool Spa','Master Spa']);
assert.deepEqual(renamed.bodies.map(b=>b.panelNames),original);
assert.equal(renamed.masterMode,'Filtration');
assert(renamed.rename(['Other Pool','Spa','spa']));
assert.deepEqual(renamed.names,['Back Pool','Garden Spa','Primary Spa']);
console.log('Installations, network validation, naming, power, heat modes, priority, jets, air, targets, lights and log checks passed.');
