// Render only recorded samples. Time stamps in the store are UTC seconds.
const shortClock=t=>new Date(t*1000).toLocaleTimeString('en-US',{hour:'numeric',minute:'2-digit'});
function estimate(p){
 if(!p.online)return '';
 return byKind(p,'BODY').map(o=>{
  const f=p.forecast?.[o.id];
  if(!f||f.state==='idle')return '';
  const name=esc(title(o)), target=degrees(o.LOTMP,unit(p));
  const at=new Date(f.eta*1000);
  const tomorrow=at.toDateString()!==new Date().toDateString();
  const time=f.eta?shortClock(f.eta)+(tomorrow?' tomorrow':''):'';
  if(f.state==='at')return '<div class="forecast"><b>'+name+'</b> · At or above '+target+' target</div>';
  const note={learning:'Measuring the warming rate · At least 5 min needed',flat:'No recent net rise · ETA unavailable',uncertain:'Warming trend uncertain · ETA unavailable'}[f.state];
  return '<div class="forecast"><b>'+name+' · '+target+'</b> '+(note?'<span>'+note+'</span>':'around <b>'+time+'</b><span>Estimated at '+num(f.rate)+'°'+unit(p)+'/h over '+Math.floor(f.seconds/60)+' min if heating continues.</span>')+'</div>';
 }).join('');
}
const charts=(()=>{
 let records=[], graphs=[], serial=0, archiveFailed=false;
 const hidden=new Set();
 const cursors=new Map();
 const hour=3600;
 function graph(box,p,rows,range,end){
  const c=box.querySelector('canvas'),g=c.getContext('2d'),u=unit(p)||({ENGLISH:'F',METRIC:'C'})[rows.at(-1)?.[3]]||'';
  const series=[[6,p.therapy?'Filtration':'Pool','#00887c'],[9,p.therapy?'Therapy':'Spa','#2d62be'],[4,'Air','#c06719'],[5,'Solar','#994791']];
  const begin=end-range;
  const setCursor=t=>cursors.set(p.host,Math.min(end,Math.max(begin,t)));
  if(cursors.has(p.host))setCursor(cursors.get(p.host));
  series.forEach(([index,label,color])=>{
   const key=p.host+index;
   if(index===5&&!hidden.has('solar'+key)){hidden.add(key);hidden.add('solar'+key)}
   const btn=document.createElement('button'),dot=document.createElement('i');
   dot.style.backgroundColor=color;
   btn.append(dot,label);btn.setAttribute('aria-pressed',String(!hidden.has(key)));
   btn.onclick=()=>{if(hidden.has(key))hidden.delete(key);else hidden.add(key);btn.setAttribute('aria-pressed',String(!hidden.has(key)));draw()};
   box.querySelector('.legend').append(btn);
  });
  const labelTime=t=>range<=24*hour?shortClock(t):new Date(t*1000).toLocaleDateString('en-US',{month:'short',day:'numeric'});
  function draw(){
   const w=c.clientWidth,h=c.clientHeight,dpr=window.devicePixelRatio||1;
   c.width=w*dpr;c.height=h*dpr;g.scale(dpr,dpr);
   const active=series.filter(([i])=>!hidden.has(p.host+i));
   const clean=rows.filter(r=>r[3]===(u==='C'?'METRIC':'ENGLISH'));
   const vals=clean.flatMap(r=>active.map(([i])=>r[i])).filter(Number.isFinite);
   const min=vals.length?Math.floor(Math.min(...vals))-2:0;
   const max=vals.length?Math.ceil(Math.max(...vals))+2:100;
   const dy=Math.max(1,Math.ceil((max-min)/4));
   const x=t=>40+(t-begin)/range*(w-56),y=v=>h-34-(v-min)/(dy*4)*(h-58);
   g.font='12px Segoe UI';g.fillStyle='#526d7a';g.lineWidth=1;
   for(let j=0;j<=4;j++){
    const v=min+j*dy,cy=y(v);
    g.textAlign='right';g.fillText(v+'°',33,cy+4);
    g.strokeStyle='#e1ebef';g.beginPath();g.moveTo(40,cy);g.lineTo(w-16,cy);g.stroke();
   }
   const labels=w<420?2:4;
   for(let k=0;k<=labels;k++){
    g.textAlign=k===0?'left':k===labels?'right':'center';g.fillText(labelTime(begin+range*k/labels),x(begin+range*k/labels),h-8);
   }
   if(!vals.length){g.textAlign='center';g.fillText(active.length?'No readings in this period':'Choose a series',w/2,h/2)}
   const cursor=cursors.get(p.host);
   const selected=cursor==null?rows.at(-1):rows.reduce((a,b)=>Math.abs(a[0]-cursor)<Math.abs(b[0]-cursor)?a:b,rows[0]);
   if(selected){
    g.beginPath();g.moveTo(x(selected[0]),15);g.lineTo(x(selected[0]),h-34);g.strokeStyle='#a8bbc7';g.stroke();
   }
   for(const [i,,color] of active){
    g.strokeStyle=color;g.fillStyle=color;g.lineWidth=2.4;g.lineJoin='round';
    g.beginPath();let last=0;
    for(const r of clean){
     if(r[i]==null){last=0;continue}
     const a=x(r[0]),b=y(r[i]);
     if(last&&r[0]-last<=90)g.lineTo(a,b);
     else{g.moveTo(a,b);g.lineTo(a+.6,b)}
     last=r[0];
    }
    g.stroke();
    if(selected&&selected[i]!=null&&clean.includes(selected)){
     g.beginPath();g.arc(x(selected[0]),y(selected[i]),4,0,Math.PI*2);g.fill();
    }
   }
   box.querySelector('output').textContent=selected?
    new Date((selected[2]||selected[0])*1000).toLocaleString('en-US',{month:'short',day:'numeric',hour:'numeric',minute:'2-digit'})+' · '+
    (!selected[2]?'Panel offline':!clean.includes(selected)?'Different units':active.map(([i,label])=>label+' '+degrees(selected[i],u)).join('  ·  ')):'No samples yet';
  }
  c.onpointermove=c.onpointerdown=e=>{setCursor(begin+(e.offsetX-40)*range/(c.clientWidth-56));draw()};
  c.onpointerleave=()=>{cursors.delete(p.host);draw()};
  c.onkeydown=e=>{if(['ArrowLeft','ArrowRight'].includes(e.key)){e.preventDefault();setCursor((cursors.get(p.host)??end)+(e.key==='ArrowLeft'?-60:60));draw()}};
  draw();return draw;
 }
 function show(panels){
  const host=$('#graphs'),end=Math.floor(Date.now()/60000)*60,range=hour*+$('#history select').value;
  const focus=document.activeElement,old=[...host.querySelectorAll('button,canvas')].indexOf(focus);
  host.replaceChildren();
  graphs=panels.map(p=>{
   const rows=records.filter(r=>r[1]===p.host&&r[0]>=end-range&&r[0]<=end);
   const box=document.createElement('div');box.className='plot';
   box.innerHTML='<h3>'+esc(p.name)+'</h3><div class="legend"></div><canvas tabindex="0" aria-label="Temperature history. Use arrow keys to inspect readings."></canvas><output></output>'+estimate(p);
   host.append(box);return graph(box,p,rows,range,end);
  });
  if(old>=0)host.querySelectorAll('button,canvas')[old]?.focus({preventScroll:true});
  const t=panels[0]?.recorded;
  $('#logStatus').textContent=t&&Date.now()/1000-t<100?'Session history · Last sample '+clock(t)+' · Select a series to hide or show it.':'Waiting for the next recording. Check the local server if this persists.';
  if(archiveFailed)$('#logStatus').textContent='Archive unavailable. Only this session is shown and exported.';
 }
 async function load(panels){
  const id=++serial;
  try{
   const res=await fetch('/api/history',{signal:AbortSignal.timeout(10000)});
   if(!res.ok)throw Error();
   const rows=await res.json();if(id!==serial)return;
   archiveFailed=res.headers.get('X-Waterline-Archive')==='unavailable';
   records=rows;show(panels);
  }catch{if(id===serial)$('#logStatus').textContent='History unavailable. Retrying on refresh.'}
 }
 window.addEventListener('resize',()=>{if(!$('#history').hidden)graphs.forEach(draw=>draw())});
 return {show,load};
})();
