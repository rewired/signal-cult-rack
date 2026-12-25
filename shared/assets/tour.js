const tour=document.querySelector('#tour'),canvas=tour.querySelector('#view');
const next=tour.querySelector('#tour-next'),pause=tour.querySelector('.sc-motion');
const chapters=[...tour.querySelectorAll('article')],links=[...tour.querySelectorAll('nav a')];
const small=matchMedia('(max-width:780px),(max-aspect-ratio:1/1)');
const reduced=matchMedia('(prefers-reduced-motion: reduce)');
const clamp=x=>Math.max(0,Math.min(1,x)),ease=x=>clamp(x)**3*(10+clamp(x)*(-15+6*clamp(x)));
const header=document.querySelector('body>header');
const downloads=document.querySelector('#combined');
document.querySelectorAll('a[href="#combined"]').forEach(a=>a.addEventListener('click',e=>{
  e.preventDefault();
  downloads.showModal();
}));
// Highlight only unambiguous desktop builds. Keep all four choices accessible.
const packages=[...downloads.querySelectorAll('[data-build]')];
const folder=downloads.querySelector('#plugin-folder');
function showFolder(a){folder.textContent='plugins-'+a.dataset.build}
for(const a of packages){
  a.addEventListener('focus',()=>showFolder(a));
  a.addEventListener('click',()=>showFolder(a));
}
async function matchPlatform(){
  const hints=navigator.userAgentData;
  if(hints?.mobile||/Android|iPhone|iPad|CrOS/.test(navigator.userAgent))return;
  const platform=hints?.platform||navigator.platform;
  const os=/Win/.test(platform)?'win':/mac/i.test(platform)?'mac':/Linux/.test(platform)?'lin':'';
  if(!os||os==='mac'&&navigator.maxTouchPoints>1)return;
  let arch='';
  if(hints?.getHighEntropyValues){
    const cpu=await hints.getHighEntropyValues(['architecture','bitness']);
    if(cpu.bitness==='64')arch=({arm:'arm64',x86:'x64'})[cpu.architecture];
  }else if(os!=='mac'&&/x86_64|Win64|x64/.test(navigator.userAgent))arch='x64';
  return packages.find(a=>a.dataset.build===os+'-'+arch);
}
const detectPlatform=downloads.querySelector('#detect-platform');
const platformResult=downloads.querySelector('#platform-result');
const folderPlaceholder=folder.textContent;
let detectionId=0;
function resetPlatform(){
  detectionId++;
  detectPlatform.disabled=false;
  platformResult.textContent='';
  folder.textContent=folderPlaceholder;
  for(const a of packages)a.classList.remove('suggested');
}
downloads.addEventListener('close',resetPlatform);
detectPlatform.addEventListener('click',async()=>{
  resetPlatform();
  const id=detectionId;
  detectPlatform.disabled=true;
  platformResult.textContent='Checking your platform…';
  const match=await matchPlatform().catch(()=>null);
  if(id!==detectionId||!downloads.open)return;
  detectPlatform.disabled=false;
  if(!match){
    platformResult.textContent='No reliable match. Choose the build for your copy of Rack below.';
    return;
  }
  match.classList.add('suggested');
  platformResult.textContent='Suggested build: '+match.textContent.replace(' ↓','')+'.';
  if(!packages.includes(document.activeElement))showFolder(match);
});
function openDownload(){
  if(location.hash==='#combined'&&!downloads.open)downloads.showModal();
}
openDownload();
addEventListener('hashchange',openDownload);
// Camera time stays independent of page length. Hold each overview for
// about 60% of a viewport so its links remain usable while scrolling.
const stops=[.64,2.28,3.92],end=stops[2];
const anchors=links.map(a=>document.querySelector(a.hash));
let path=[],range=0;
function layout(){
  if(tour.classList.contains('offline'))return;
  range=tour.offsetHeight-canvas.clientHeight;
  const hold=range*.30/5.4;
  path=[[0,0]];
  stops.forEach((t,i)=>{
    const x=anchors[i].offsetTop;
    path.push([x-hold,t],[x,t],[x+hold,t]);
  });
  path.push([range,end]);
}
function cameraTime(x){
  for(let i=1;i<path.length;i++){
    const [right,b]=path[i], [left,a]=path[i-1];
    if(x<=right)return a+(b-a)*clamp((x-left)/(right-left));
  }
  return end;
}
function scrollDistance(t){
  const at=stops.indexOf(t);
  if(at>=0)return anchors[at].offsetTop;
  for(let i=1;i<path.length;i++){
    const [right,b]=path[i], [left,a]=path[i-1];
    if(t<b)return left+(right-left)*clamp((t-a)/(b-a));
  }
  return range;
}
const words=[...tour.querySelectorAll('.tour-words span')];
function revealWords(p){
  let amount=0;
  for(const word of words){
    const t=(p-Number(word.dataset.at))/.074;
    const strength=ease((1-Math.abs(t))/.48);
    if(strength===0||reduced.matches){
      word.style.visibility='hidden';
      continue;
    }
    amount=strength;word.style.visibility='visible';
    // Successive horizontal slices reveal the shared kit's eroded lettering.
    const fragments=[];
    for(let i=0;i<34;i++){
      const offset=clamp(strength*1.75-((i*17)%29)/38);
      const x=t<0?offset:1-offset;
      const origin=t<0?0:100;
      fragments.push(origin+'% '+i*100/34+'%',x*100+'% '+i*100/34+'%',
        x*100+'% '+(i+1)*100/34+'%',origin+'% '+(i+1)*100/34+'%');
    }
    word.style.clipPath=strength===1?'none':'polygon('+fragments.join(',')+')';
    word.style.opacity=strength;
    word.style.transform='translateY('+(-50-t*8)+'%)';
  }
  tour.style.setProperty("--word-strength",amount);
}
let active=false,position=0,goal=0,speed=0,flight=null,previous=0;
function measure(snap=false){
  const rect=tour.getBoundingClientRect();
  if(tour.classList.contains('offline')){active=false;return}
  const top=rect.top-header.offsetHeight;
  active=rect.top<innerHeight&&rect.bottom>header.offsetHeight;
  goal=cameraTime(-top);
  // Once the sticky area releases, never leave a travelling close-up
  // clipped at the top or bottom of the next section.
  const jump=!flight&&Math.abs(goal-position)>.30;
  if(snap===true||jump||!previous||!active||reduced.matches||rect.bottom<canvas.clientHeight+header.offsetHeight-1||top>1){
    position=reduced.matches?Math.round(goal):goal;
    speed=0;
  }
}
let rendered=-1;
function update(now){
  const dt=Math.max(0,Math.min(.05,(now-previous)/1000));previous=now;
  requestAnimationFrame(update);
  if(!active)return;
  if(flight){
    const dist=flight.to-position;
    const cableSlow=ease((.18-Math.abs(position-(stops[1]+.645)))/.10);
    speed=Math.min(.098-.041*cableSlow,speed+dt*.45,Math.sqrt(Math.abs(dist)*.9));
    position+=Math.sign(dist)*Math.min(Math.abs(dist),speed*dt);
    scrollTo({top:tour.offsetTop-header.offsetHeight+scrollDistance(position),behavior:'instant'});
    if(position===flight.to){history.pushState(null,'',flight.hash);flight=null;speed=0}
  }else if(!reduced.matches){
    const diff=position-goal;
    const k=speed+diff*13,e=Math.exp(-13*dt);
    position=end*clamp((position+(diff+k*dt)*e-diff)/end);
    speed=(speed-k*13*dt)*e;
    if(Math.abs(position-goal)<.00015&&Math.abs(speed)<.002){position=goal;speed=0}
  }
  if(position===rendered)return;
  rendered=position;
  revealWords(position);
  const i=position<1.6?0:position<2.88?1:2;
  const tone=['var(--sc-audio)','var(--sc-video-text)','var(--sc-link)'];
  const part=position<stops[1]?0:1;
  const change=ease((position-(part===0?1.49:2.79))/.14);
  tour.style.setProperty('--tone','color-mix(in srgb,'+tone[part]+' '+(100-100*change)+'%,'+tone[part+1]+')');
  tour.style.setProperty('--track',position/end*100+'%');
  chapters.forEach((card,j)=>{
    const opacity=1-ease((Math.abs(position-stops[j])-.025)/.075);
    card.inert=opacity<.15;card.style.opacity=opacity;
    if(i===j)links[j].setAttribute('aria-current','location');else links[j].removeAttribute('aria-current');
  });
  const destination=stops.findIndex(stop=>position<stop-.025);
  const title=['Audio overview ↓','Video overview ↓','Link overview ↓'][destination]||'Patchport ↓';
  if(next.textContent!==title)next.textContent=title;
  next.href=links[destination]?.hash||'#patchport';
  canvas.dataset.progress=position.toFixed(4);
}
for(const type of ['touchstart','pointerdown','wheel','keydown','popstate','resize']){
  addEventListener(type,()=>{if(flight){speed=0;flight=null;measure()}},{passive:true});
}
tour.addEventListener('click',event=>{
  const a=event.target.closest('a');
  if(!a||tour.classList.contains('offline')||reduced.matches||event.ctrlKey||event.metaKey||event.shiftKey)return;
  const to=links.findIndex(l=>l.hash===a.hash);
  if(to<0||a!==next)return;
  event.preventDefault();
  speed=0;flight={to:stops[to],hash:a.hash};
});
addEventListener('scroll',measure,{passive:true});
addEventListener('hashchange',()=>{flight=null;measure(true)});
addEventListener('resize',()=>{
  if(tour.classList.contains('offline'))return;
  const preserve=active&&Math.abs(goal-position)<.002&&stops.includes(goal)&&
    Math.abs(canvas.getBoundingClientRect().top-header.offsetHeight)<2;
  layout();
  if(preserve)scrollTo({top:tour.offsetTop-header.offsetHeight+scrollDistance(goal),behavior:'instant'});
  measure(true);
});
function fallback(error){
  if(error)console.warn('Static module overview',error);
  pending(false);
  tour.classList.add('offline');
  active=false;
  flight=null;
  chapters.forEach(card=>card.inert=false);
}
const loader=tour.querySelector('.tour-loading');
const bar=loader.querySelector('progress'),percent=bar.previousElementSibling;
function pending(waiting){
  const visible=!loader.hidden;
  if(visible!==waiting)loader.hidden=!waiting;
}
async function readModel(response){
  if(!response.ok)throw Error('Filter Cult GLB '+response.status);
  // Fetch streams decoded bytes even when Pages sends the compressed length.
  const size=Number(loader.dataset.modelBytes);
  if(!size||!response.body)return response.arrayBuffer();
  const reader=response.body.getReader(),chunks=[];
  let received=0;
  try{
    while(true){
      const {value,done}=await reader.read();
      if(done)break;
      chunks.push(value);
      received+=value.byteLength;
      bar.value=Math.floor(100*received/size);
      percent.textContent=bar.value+'%';
    }
    return new Blob(chunks).arrayBuffer();
  }finally{
    bar.removeAttribute('value');
    percent.textContent='';
  }
}
// Share the pending download with a fast scroll. Decode only when the tour starts.
let model,started=false;
function downloadModel(priority){
  return model??=fetch('assets/3d/filtercult.glb',{priority}).then(readModel);
}
function hasWebGL(){
  const gl=canvas.getContext('webgl2',{alpha:true,antialias:true});
  return gl&&!gl.isContextLost();
}
function warmModel(){
  const connection=navigator.connection;
  if(started||reduced.matches||document.hidden||connection?.saveData||
     ['slow-2g','2g'].includes(connection?.effectiveType)||
     tour.getBoundingClientRect().bottom<=0||tour.classList.contains('offline')||!hasWebGL())return;
  downloadModel('low').catch(()=>{model=null});
}
async function start(){
  if(reduced.matches)return;
  try{
    if(!hasWebGL())return fallback();
    canvas.addEventListener('webglcontextlost',()=>fallback());
    tour.classList.remove('offline');
    layout();
    measure(true);
    requestAnimationFrame(update);
    started=true;
    pending(true);
    downloadModel('auto').catch(()=>{model=null});
    const {build}=await import('./3d/engine.js?v=31');
    await build({pending,loadModel:()=>downloadModel('auto').finally(()=>{model=null}),stops,canvas,small,pause,ease,clamp,fallback,
      get active(){return active},get position(){return position}});
  }catch(error){fallback(error)}
}
reduced.addEventListener('change',()=>{if(reduced.matches)fallback()});
if(!reduced.matches){
  tour.classList.remove('offline');
  layout();
  async function afterLoad(){
    await document.querySelector('.sc-scene img').decode().catch(()=>{});
    if(window.requestIdleCallback)requestIdleCallback(warmModel,{timeout:1500});
    else setTimeout(warmModel,100);
  }
  if(document.readyState==='complete')afterLoad();
  else addEventListener('load',afterLoad,{once:true});
  function approach(){
    const rect=tour.getBoundingClientRect();
    if(rect.top>innerHeight*(scrollY>0 ? .85 : .52)||rect.bottom<=0)return;
    removeEventListener('scroll',approach);
    removeEventListener('resize',approach);
    start();
  }
  addEventListener('scroll',approach,{passive:true});
  addEventListener('resize',approach);
  approach();
}
