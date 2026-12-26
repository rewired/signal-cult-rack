import * as T from 'three';
import {bases,depths,plugged,names,defaults,valuesAt,clamp} from './oled.js';

const mm=5.08/15;
import layout from '../../audio/docs/filtercult/panel.json';
import side from '../../audio/docs/filtercult/control.json';
const sideIds=[4,5,7,8];
export const dials=[...layout.knobs,...side.knobs.map(k=>({...k,id:sideIds[k.id],x:k.x-side.width}))];
const dial=i=>dials.find(k=>k.id===i);
export const center=i=>(dial(i).x-layout.width/2)*mm;
export const capY=i=>(layout.height/2-dial(i).y)*mm;
export const cvJack=i=>{
  const slot=sideIds.indexOf(i),left=i===0||slot>=0;
  const panel=left?side:layout;
  const {x,y}=panel.ports.find(p=>p.type==='input'&&p.id===(slot>=0?slot+3:i));
  return [(x-layout.width/2-(left?side.width:0))*mm,(layout.height/2-y)*mm];
};
export function bindEncoders(canvas,camera,oled,time,stopOrbit,update,offset=0){
  const readout=document.querySelector('#readout'),ray=new T.Raycaster();
  let active=null,hover=null;
  const dialog=document.querySelector('#types'),list=document.querySelector('#type-options');
  const search=document.querySelector('#type-search'),count=oled.labels.length;
  const current=()=>Math.round(bases[0]*(count-1));
  function choose(n){
    bases[0]=((n+count)%count)/(count-1);
    update(0);
    if(dialog.open)dialog.close();
    show(null);
  }
  const options=oled.labels.map(([name],i)=>{
    const button=document.createElement('button'),number=document.createElement('span');
    number.textContent=String(i+1).padStart(2,'0');
    button.append(number,name);button.onclick=()=>choose(i);
    list.append(button);return button;
  });
  function filterOptions(){
    const q=search.value.toLowerCase().trim();
    options.forEach((b,i)=>{
      b.hidden=/^\d+$/.test(q)?Number(q)!==i+1:!oled.labels[i][0].toLowerCase().includes(q);
      b.setAttribute('aria-pressed',String(i===current()));
    });
    document.querySelector('#type-empty').hidden=options.some(b=>!b.hidden);
    list.scrollTop=0;
  }
  function openTypes(){
    stopOrbit();show(null);search.value='';filterOptions();dialog.showModal();
    options[current()].scrollIntoView({block:'nearest'});search.focus();
  }
  search.oninput=filterOptions;
  search.onkeydown=e=>{
    if(e.key==='Enter'||e.key==='ArrowDown'){
      e.preventDefault();
      const b=options.find(b=>!b.hidden);
      if(e.key==='Enter')b?.click();else b?.focus();
    }
  };
  dialog.addEventListener('click',e=>{
    if(e.target!==dialog)return;
    const r=dialog.getBoundingClientRect();
    if(e.clientX<r.left||e.clientX>r.right||e.clientY<r.top||e.clientY>r.bottom)dialog.close();
  });
  window.addEventListener('keydown',e=>{
    if(e.key.toLowerCase()==='t'&&!e.repeat&&!e.ctrlKey&&!e.metaKey&&!e.altKey&&!canvas.hidden&&!active&&!document.querySelector('dialog[open]')){
      e.preventDefault();openTypes();
    }
  });
  function hit(event){
    const rect=canvas.getBoundingClientRect();
    ray.setFromCamera(new T.Vector2((event.clientX-rect.left)*2/rect.width-1,1-(event.clientY-rect.top)*2/rect.height),camera);
    const at=z=>ray.ray.intersectPlane(new T.Plane(new T.Vector3(0,0,1),-z),new T.Vector3());
    const face=at(.08),top=at(4.67);
    if(!face||!top)return null;
    const glass=at(.5);
    if(glass){
      const x=(glass.x-offset)/mm+225,y=190-glass.y/mm;
      if(Math.abs(y-331)<=12&&Math.abs(x-218)<=12)return {kind:'menu',i:0};
    }
    face.x-=offset;top.x-=offset;
    // The projected side of the cap belongs to Base, even at oblique views.
    const delta=top.clone().sub(face);delta.z=0;
    for(const {id:i,radius,size} of dials){
      const dx=center(i)-face.x,dy=capY(i)-face.y;
      const along=clamp((dx*delta.x+dy*delta.y)/Math.max(delta.lengthSq(),1e-8));
      if(Math.hypot(dx-along*delta.x,dy-along*delta.y)<radius*mm)return {i,kind:'base'};
    }
    for(const {id:i,radius,size} of dials){
      if(Math.hypot(center(i)-face.x,capY(i)-face.y)<=size*.5*mm)return {i,kind:'depth'};
      const [x,y]=cvJack(i);
      if(!offset&&Math.hypot(x-face.x,y-face.y)<4.15)return {i,kind:'jack'};
    }
    return null;
  }
  function show(h){
    if(!h&&(!hover||readout.dataset.owner==='drift')){hover=null;return}
    hover=h;readout.dataset.owner='filter';
    canvas.style.cursor=h?(['base','depth'].includes(h.kind)?'ns-resize':'pointer'):'';
    readout.hidden=!h;
    if(!h)return;
    const {i,kind}=h;
    const mode=Math.round(valuesAt(time())[0]*80);
    const extra=i===4||i===5?oled.labels[mode][i-3]:null;
    const title=extra||names[i];
    const value=i===0?oled.labels[Math.round(bases[0]*80)][0]:
      i===1?Math.round(18*2**(bases[i]*10))+' Hz':Math.round(bases[i]*100)+' %';
    const signed=(depths[i]>0?'+':'')+Math.round(depths[i]*100)+' %';
    const detail=kind==='jack'?'CV '+(plugged[i]?'trennen':'verbinden'):
      kind==='depth'?'Influence '+signed+(plugged[i]?'':' · CV getrennt'):'Base '+value;
    const action={prev:'Vorheriger Filtertyp',next:'Nächster Filtertyp',menu:'Filtertyp wählen  ·  T'};
    const text=action[kind]||title+'  ·  '+detail+(extra===''?' · inaktiv':'');
    if(readout.textContent!==text)readout.textContent=text;
    readout.dataset.index=String(i);readout.dataset.kind=kind;
    readout.dataset.base=String(bases[i]);readout.dataset.influence=String(depths[i]);
    readout.dataset.connected=String(plugged[i]);
  }
  function edit(i,kind,x){
    if(kind==='base')bases[i]=i?clamp(x):Math.round(clamp(x)*80)/80;
    else if(kind==='depth')depths[i]=Math.max(-1,Math.min(1,x));
    update(i);show({i,kind});
  }
  function block(e){e.preventDefault();e.stopImmediatePropagation()}
  canvas.addEventListener('pointerdown',e=>{
    if(active){block(e);return}
    if(e.button!==0||!e.isPrimary)return;
    const h=hit(e);if(!h)return;
    stopOrbit();block(e);
    canvas.setPointerCapture(e.pointerId);
    active={...h,id:e.pointerId,x:e.clientX,y:e.clientY,value:(h.kind==='base'?bases:depths)[h.i]};
    show(h);
  },true);
  canvas.addEventListener('pointermove',e=>{
    if(!active){if(!e.buttons&&e.pointerType!=='touch')show(hit(e));return}
    block(e);
    if(active.id!==e.pointerId||!['base','depth'].includes(active.kind))return;
    const {i,kind}=active;
    const dy=active.y-e.clientY;
    active.y=e.clientY;
    const span=kind==='base'?1:2;
    active.value+=dy*span/(e.shiftKey?2200:220);
    active.value=Math.min(1,Math.max(1-span,active.value));
    if(kind==='depth'&&Math.abs(active.value)<.005)active.value=0;
    edit(i,kind,active.value);
  },true);
  function end(e){
    if(!active||active.id!==e.pointerId)return;
    block(e);
    const {i,kind,x,y}=active;active=null;
    if(kind==='jack'&&e.type==='pointerup'&&Math.hypot(e.clientX-x,e.clientY-y)<6){
      plugged[i]=!plugged[i];update(i);
    }
    if(canvas.hasPointerCapture(e.pointerId))canvas.releasePointerCapture(e.pointerId);
    if(['prev','next','menu'].includes(kind)&&e.type==='pointerup'&&hit(e)?.kind===kind){
      if(kind==='menu')openTypes();else choose(current()+(kind==='next'?1:-1));
      return;
    }
    show(e.pointerType==='touch'||e.type!=='pointerup'?null:hit(e));
  }
  for(const name of ['pointerup','pointercancel','lostpointercapture'])canvas.addEventListener(name,end,true);
  canvas.addEventListener('pointerleave',()=>{if(!active)show(null)});
  canvas.addEventListener('dblclick',e=>{
    const h=hit(e);if(!h)return;
    block(e);
    if(['base','depth'].includes(h.kind))edit(h.i,h.kind,h.kind==='base'?defaults[h.i]:h.i===1?1:0);
  },true);
  canvas.addEventListener('wheel',e=>{if(active)block(e);else show(null)},{capture:true,passive:false});
  return ()=>{if(hover&&!active)show(null)};
}
