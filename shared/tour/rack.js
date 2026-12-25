import * as T from 'three';
import {cvJack} from './encoders.js';
const mm=5.08/15;
export const left=-97.02,right=106.68,video=204.27;
export function buildCase(parent,extra=0){
  const scene=new T.Group();scene.position.x=-extra/2;parent.add(scene);
  const material=(color,metalness=.6,roughness=.38)=>new T.MeshStandardMaterial({color,metalness,roughness});
  const black=material(0x191b1e),edge=material(0x44474c),rail=material(0x777a80,.84,.32);
  const dark=material(0x090b0d,.2,.6);

  function put(parent,geo,mat,x,y,z){
    const o=new T.Mesh(geo,mat);o.position.set(x,y,z);
    o.castShadow=true;o.receiveShadow=true;parent.add(o);return o;
  }
  function bar(x,y,z,w,h,d,mat,r=.24){
    const shape=new T.Shape(),a=w/2-r,b=h/2-r;
    shape.moveTo(-a,-b);shape.lineTo(-a,b);shape.lineTo(a,b);shape.lineTo(a,-b);shape.closePath();
    const g=new T.ExtrudeGeometry(shape,{depth:d-r*2,bevelSize:r,bevelThickness:r,bevelSegments:4});
    return put(scene,g,mat,x,y,z-d/2+r);
  }
  bar(0,0,-23,461.14+extra,145,38,black,1.3);
  for(const s of [-1,1]){
    bar(0,s*68.6,-1.7,449.14+extra,8.4,6,edge);
    bar(0,s*69.7,1.4,449.14+extra,2.4,.65,black,.12);
    bar(0,s*65.6,1.35,449.14+extra,1.75,.46,rail,.12);
    bar(0,s*72.1,1.25,449.14+extra,.7,.55,rail,.12);
    bar(s*(228.97+extra/2),0,-19.5,9.3,146,46,edge,1);
    bar(s*(228.97+extra/2),0,3.54,5.6,141,.5,black,.17);
    for(const y of [-66,66]){
      const head=put(scene,new T.CylinderGeometry(1.86,1.95,.5,32),rail,s*(228.97+extra/2),y,3.95);
      head.rotation.x=Math.PI/2;
      const hex=put(scene,new T.CylinderGeometry(.96,.96,.08,6),dark,s*(228.97+extra/2),y,4.21);
      hex.rotation.x=Math.PI/2;
    }
  }
}

const colors=[0xffb437,0x3695ef,0x00b56e,0x3695ef,0x00b56e,0x3695ef,0xf3374b,0xe548d0];
const kinds=['V/OCT','GATE','DRIFT','EOS','VEL'];
const source=(x,y,name,channel,lane)=>({p:new T.Vector3(x,y,0),name,channel,lane,out:true});
function sockets(seq){
  const outputs=[];
  for(let i=0;i<8;i++)for(let j=0;j<5;j++){
    outputs.push(source(left+(595+j*32-375)*mm,(124-38*i)*mm,kinds[j]+' 0'+(i+1),j,i));
  }
  outputs.push(source(left+185*mm,173*mm,'CLK OUT',5,0));
  const inputs=['Type','Cutoff','Resonance','Drive','Shape','Detail','Mix'].map((name,i)=>({
    name,id:i,p:new T.Vector3(right+cvJack(i)[0],cvJack(i)[1],0)
  }));
  for(let i=0;i<8;i++)inputs.push({name:'Drift · '+seq.names[i],id:i+7,p:new T.Vector3(left-284*mm,(124-i*38)*mm,0)});
  inputs.push({name:'Blend · MIX',id:15,p:new T.Vector3(video-29*mm,9*mm,0)});
  return {outputs,inputs};
}
export function wire(scene,inserted=false,accent=null){
  const group=new T.Group(),body=new T.MeshStandardMaterial({roughness:.39,metalness:.04});
  const boot=body.clone(),metal=new T.MeshStandardMaterial({color:0xb1b5b8,metalness:.87,roughness:.27});
  const grip=new T.MeshStandardMaterial({color:0x14201e,roughness:.5});
  const ends=[new T.Group(),new T.Group()];
  for(const end of ends){
    function sleeve(z,h,r,r2,mat){
      const o=new T.Mesh(new T.CylinderGeometry(r2,r,h,32),mat);
      o.position.z=z+h/2;o.rotation.x=Math.PI/2;o.castShadow=true;end.add(o);
    }
    if(inserted)sleeve(2.4,.8,1.72,1.72,metal);
    else{
      sleeve(-9,12.2,1.72,1.72,metal);
      for(const z of [-6,-2])sleeve(z,.65,1.74,1.74,grip);
    }
    sleeve(3.2,1,3.22,3.5,boot);sleeve(4.2,9,3.5,3.46,body);
    sleeve(13.2,1.2,3.46,2.74,boot);sleeve(14.4,6.6,2.72,1.66,grip);
    for(let i=0;i<4;i++)sleeve(15+i*1.35,.67,2.83-i*.2,2.75-i*.2,boot);
    for(const z of [5,6.1,11,12.1])sleeve(z,.39,3.57,3.57,boot);
    group.add(end);
  }
  const cord=new T.Mesh(new T.BufferGeometry(),body);cord.castShadow=true;group.add(cord);scene.add(group);
  function shape(a,b,channel=2,drag=false,layer=0,via=null){
    ends[0].position.copy(a);ends[1].position.copy(b);
    body.color.set(accent??colors[channel]??0x3695ef);boot.color.copy(body.color).multiplyScalar(.69);
    const length=a.distanceTo(b),sag=Math.min(43,10+length*.27);
    const span=Math.min(1,length/48),z=42+layer*3;
    const start=a.clone(),finish=b.clone();start.z+=20;finish.z+=20;
    const path=new T.CatmullRomCurve3(via?[start,...via,finish]:[start,start.clone().add(new T.Vector3(0,0,4)),
      new T.Vector3(a.x+(b.x-a.x)*.04,a.y-7,z-6+a.z*.5),
      new T.Vector3(a.x+(b.x-a.x)*.21,a.y*.69+b.y*.31-sag*.25,z+2),
      new T.Vector3((a.x+b.x)*.5,Math.min(a.y,b.y)-sag*.76,z+6),
      new T.Vector3(a.x*.28+b.x*.72,Math.min(a.y,b.y)-sag,z),
      new T.Vector3(a.x*.06+b.x*.94,b.y-7*span,z-7+b.z*.5),
      finish.clone().add(new T.Vector3(0,0,4)),finish]);
    cord.geometry.dispose();cord.geometry=new T.TubeGeometry(path,drag?64:144,1.54,drag?10:18,false);
  }
  return {shape,group,get path(){return cord.geometry.parameters.path},dispose(){
    scene.remove(group);group.traverse(o=>o.geometry?.dispose());
    for(const m of [body,boot,metal,grip])m.dispose();
  }};
}
export function patchbay(scene,canvas,camera,seq,stop,changed,bank){
  const {outputs,inputs}=sockets(seq);
  bank?.register(outputs,inputs);
  const ports=[...outputs,...inputs],links=new Map(),history=new Map();
  let faded=false;
  const ray=new T.Raycaster(),out=document.querySelector('#readout');
  const halo=new T.RingGeometry(4.26,4.85,48);
  for(const port of ports){
    port.light=new T.Mesh(halo,new T.MeshBasicMaterial({color:0x20e6c1,transparent:true,opacity:.6,depthTest:false}));
    port.light.position.copy(port.p);port.light.position.z=2.1;port.light.visible=false;
    port.light.renderOrder=10;scene.add(port.light);
  }
  function fade(c){
    c.group.traverse(o=>{
      if(!o.isMesh)return;
      o.material.transparent=faded;o.material.opacity=faded?.22:1;
      o.material.depthWrite=!faded;o.material.needsUpdate=true;o.castShadow=!faded;
    });
  }
  function connect(src,dst){
    const c=wire(scene);c.shape(src.p,dst.p,src.channel,false,links.size%4);
    fade(c);links.set(dst,{src,dst,c});history.set(dst,src);
  }
  function disconnect(link){links.delete(link.dst);link.c.dispose()}
  connect(outputs[2],inputs[1]);
  const signal=i=>{
    const src=links.get(inputs[i])?.src;
    return src?src.read?src.read():seq.voltage(src.lane,src.channel):null;
  };
  function report(){
    canvas.dataset.patch=JSON.stringify([...links.values()].map(l=>[l.src.name,l.dst.name]));
    changed(signal);
  }
  function project(e,z){
    const r=canvas.getBoundingClientRect();
    ray.setFromCamera(new T.Vector2((e.clientX-r.left)*2/r.width-1,1-(e.clientY-r.top)*2/r.height),camera);
    return ray.ray.intersectPlane(new T.Plane(new T.Vector3(0,0,1),-z),new T.Vector3());
  }
  function find(e,grabbing=false){
    const pt=project(e,1.7);if(!pt)return;
    const dist=p=>Math.hypot(p.p.x-pt.x,p.p.y-pt.y);
    let best,near=grabbing?4.25:5.25;
    for(const port of ports){const d=dist(port);if(d<near){best=port;near=d}}
    if(!best&&grabbing){
      for(const z of [6,11,16,20]){
        const v=project(e,z);if(!v)continue;
        for(const {src,dst} of links.values())for(const p of [src,dst]){
          if(Math.hypot(v.x-p.p.x,v.y-p.p.y)<3.5)return p;
        }
      }
    }
    return best;
  }
  let drag=null;
  const block=e=>{e.preventDefault();e.stopImmediatePropagation()};
  const portLink=p=>p.out?[...links.values()].reverse().find(l=>l.src===p):links.get(p);
  function status(msg){
    out.hidden=!msg;out.dataset.owner='patch';out.dataset.kind='jack';out.textContent=msg||'';
    canvas.style.cursor=msg?(drag?'grabbing':'grab'):'';
  }
  function valid(p){
    return p&&!!p.out!==!!drag.fixed.out&&(p.out||!links.has(p)||links.get(p)===drag.old);
  }
  function move(e){
    const d=drag,p=find(e),target=valid(p)?p:null;
    const free=target?.p||project(e,12);if(!free)return;
    const src=d.fixed.out?d.fixed:target;
    d.c.shape(d.fixed.out?d.fixed.p:free,d.fixed.out?free:d.fixed.p,src?.channel,true);
    d.target=target;d.invalid=!!p&&!target;
    for(const port of ports){
      port.light.visible=!!valid(port);
      if(port.light.visible){
        port.light.material.opacity=port===target?1:.42;
        port.light.scale.setScalar(port===target?1.26:1);
      }
    }
    status(target?(src.name+' → '+(d.fixed.out?target:d.fixed).name):p?'Hier nicht möglich · Esc zum Abbrechen':
      d.fixed.name+' · '+(d.fixed.out?'Eingang':'Ausgang')+' wählen'+(d.old?' · Frei loslassen zum Trennen':''));
    changed();
  }
  function finish(cancel){
    const d=drag;if(!d)return;drag=null;
    if(canvas.hasPointerCapture(d.id))canvas.releasePointerCapture(d.id);
    for(const port of ports)port.light.visible=false;
    d.c?.dispose();
    if(d.old)d.old.c.group.visible=true;
    if(!cancel&&!d.invalid){
      if(d.moved){
        if(d.old)disconnect(d.old);
        if(d.target)connect(d.fixed.out?d.fixed:d.target,d.fixed.out?d.target:d.fixed);
      }else if(!d.fork){
        if(d.old)disconnect(d.old);
        else if(!d.port.out&&history.has(d.port))connect(history.get(d.port),d.port);
      }
    }
    status(null);report();
  }
  canvas.addEventListener('pointerdown',e=>{
    if(drag){block(e);return}
    if(!e.isPrimary||e.button!==0)return;
    const port=find(e,true);if(!port)return;
    block(e);stop();canvas.focus({preventScroll:true});canvas.setPointerCapture(e.pointerId);
    const fork=port.out&&(e.ctrlKey||e.metaKey||e.shiftKey),old=fork?null:portLink(port);
    drag={port,old,fork,fixed:old?(port.out?old.dst:old.src):port,x:e.clientX,y:e.clientY,id:e.pointerId};
    status(port.name+' · Ziehen zum Verkabeln');
  },true);
  canvas.addEventListener('pointermove',e=>{
    if(!drag){
      if(e.buttons||e.pointerType==='touch')return;
      const p=find(e,true);
      if(!p){if(out.dataset.owner==='patch')status(null);return}
      block(e);
      const l=portLink(p);
      const v=p.out?p.read?p.read():seq.voltage(p.lane,p.channel):signal(p.id);
      status((l?l.src.name+' → '+l.dst.name:p.name)+(v===null?' · Kabel ziehen':' · '+v.toFixed(2)+' V'));return;
    }
    block(e);if(e.pointerId!==drag.id)return;
    if(!drag.moved){
      if(Math.hypot(e.clientX-drag.x,e.clientY-drag.y)<4)return;
      drag.moved=true;drag.c=wire(scene);if(drag.old){drag.old.c.group.visible=false;changed(null,true)}
    }
    move(e);
  },true);
  for(const type of ['pointerup','pointercancel','lostpointercapture'])canvas.addEventListener(type,e=>{
    if(!drag||e.pointerId!==drag.id)return;
    block(e);if(drag.moved&&type==='pointerup')move(e);
    finish(type!=='pointerup');
  },true);
  canvas.addEventListener('pointerleave',()=>{if(!drag&&out.dataset.owner==='patch')status(null)});
  canvas.addEventListener('dblclick',e=>{if(find(e,true))block(e)},true);
  canvas.addEventListener('wheel',e=>{if(drag)block(e)},{capture:true,passive:false});
  window.addEventListener('keydown',e=>{if(drag&&e.key==='Escape'){block(e);finish(true)}},true);
  window.addEventListener('blur',()=>finish(true));
  report();
  return {signal,fade(on){
    faded=on;
    for(const l of links.values())fade(l.c);
    changed(null,true);
  },summary(hz){
    const l=links.get(inputs[1])||[...links.values()].at(-1);
    if(!l)return 'DRIFT 01  ·  getrennt';
    return l.src.name+'  ·  '+signal(l.dst.id).toFixed(2)+' V  →  '+l.dst.name+(l.dst.id===1?'  '+Math.round(hz)+' Hz':'')+(links.size>1?'  ·  '+links.size+' Kabel':'');
  }};
}
