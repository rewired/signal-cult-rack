import {coverGlass} from './glass.js';
import {BPM,stepPosition} from './transport.js';
import {editors,tabs} from './drift-pages.js';
import * as T from 'three';
import {surface,ring,clamp} from './oled.js';
const mm=5.08/15,X=x=>(x-375)*mm,Y=y=>(190-y)*mm;
// Rack audio/src/drift/panel.hpp: CV input, caption/value, encoder.
const cvRow={input:91,caption:109,encoder:186};
const rows=Array.from({length:8},(_,i)=>i),cy=i=>66+38*i;
const mint='#20e6c1',white='#efefec',dark='#202023';
const fields=[[77,60],[141,66],[211,28],[243,83],[330,53]];
function text(g,x,y,s,size=8.5,color=white,align='center',family='Arial',width=160){
  g.font=size+'px '+family;g.textAlign=align;g.textBaseline='middle';g.fillStyle=color;
  g.fillText(s,x,y,width);
}
function rect(g,x,y,w,h,c,r=1){
  g.beginPath();g.roundRect(x,y,w,h,r);g.fillStyle=c;g.fill();
}
export function panelTitle(g,x,title,theme='dark'){
  g.save();
  g.font='12.2px Ox';g.letterSpacing='.8px';
  g.textAlign='left';g.textBaseline='alphabetic';
  g.fillStyle=theme==='light'?'#141414':'#f4f4f4';
  g.fillText(title,x,25.3);
  g.restore();
}
// The Monitor capture includes its old printed title.
export function videoTitle(g,title){
  g.save();
  g.fillStyle='#252527';g.fillRect(40,12,65,18);
  panelTitle(g,16+30*70/108+7,title);
  g.restore();
}
function print(data,svg,logo){
  const c=document.createElement('canvas');c.width=3750;c.height=1900;
  const g=c.getContext('2d');g.scale(5,5);g.drawImage(svg,0,0,750,380);
  // Leave the larger physical M3 head clear of the white output field.
  g.save();
  g.beginPath();g.arc(750-3.498/mm,3.343/mm,10.6,0,Math.PI*2);g.clip();
  g.fillStyle='#252527';g.fillRect(728,0,22,22);g.restore();
  // Match sc::ui::PanelBrand on the dark Rack panel.
  const markWidth=30*logo.width/logo.height;
  g.drawImage(logo,76,6,markWidth,30);g.drawImage(logo,589,361,9,14);
  panelTitle(g,76+markWidth+7,'drift');
  g.letterSpacing='.9px';
  text(g,604,368,'SIGNAL CULT AUDIO',8,white,'left','Ox');g.letterSpacing='0px';
  for(const [x,y,name] of data.inputPlaces)text(g,x,y+19,name);
  for(const [x,y,name] of data.buttons)text(g,x,y+(name==='ROLL'?-14:19),name);
  for(const [y,s] of [[57,'SYNC'],[173,'KEY'],[246,'CV']])text(g,36,y,s);
  text(g,560,34,'CLK OUT',8.5,dark);text(g,659,10,'OUTPUTS  /  x8',8.5,dark);
  ['V/OCT','GATE','DRIFT','EOS','VEL'].forEach((s,i)=>{
    g.save();g.translate(589+i*32,37);g.rotate(-Math.PI/4);text(g,0,0,s,8.5,dark,'left');g.restore();
  });
  for(const i of rows){
    text(g,560,cy(i),'0'+(i+1),11,dark,'center','monospace');
    text(g,cvRow.caption,cy(i)-6,data.panelNames[i],9,white,'left','Arial',56);
    text(g,458,cy(i)-8,data.panelNames[i+8],9,white,'left');
  }
  text(g,470,10,'LOW');text(g,514,10,'HIGH');
  return new T.CanvasTexture(c);
}
export function plate(root,ports,width=750){
  const X=x=>(x-width/2)*mm;
  const w=X(width),h=Y(0),shape=new T.Shape();
  shape.moveTo(-w,-h);shape.lineTo(-w,h);shape.lineTo(w,h);shape.lineTo(w,-h);shape.closePath();
  for(const [x,y] of ports){
    const hole=new T.Path();hole.absarc(X(x),Y(y),2.42,0,2*Math.PI,false);shape.holes.push(hole);
  }
  const geo=new T.ExtrudeGeometry(shape,{depth:1.72,bevelThickness:.14,bevelSize:.12,bevelSegments:3,curveSegments:18});
  geo.translate(0,0,-1.86);
  const a=geo.attributes.position,uv=geo.attributes.uv;
  for(let i=0;i<a.count;i++)uv.setXY(i,.5+a.getX(i)/(2*w),.5-a.getY(i)/(2*h));
  geo.clearGroups();
  root.add(new T.Mesh(geo,{name:'web_Anodized graphite'}));
}
export function hardware(root,model,ports,width=750,vcv=false,encoders=null){
  const X=x=>(x-width/2)*mm;
  model.updateMatrixWorld(true);
  const seen=new Set();
  model.traverse(o=>{
    if(!o.isMesh)return;
    // Keep Filter Rite's physical screw clearances regardless of panel width.
    if(o.parent.userData.part==='BoltFactory | M3'){
      const screw=new T.Mesh(o.geometry,o.material);
      screw.applyMatrix4(o.matrixWorld);
      if(vcv&&width===45&&screw.position.x>0)return;
      if(vcv)screw.position.x=Math.sign(screw.position.x)*(width/2-22.5)*mm;
      else screw.position.x+=Math.sign(screw.position.x)*(width-450)*mm/2;
      root.add(screw);
      return;
    }
    if(seen.has(o.geometry))return;
    seen.add(o.geometry);
    const name=o.material.name.slice(4),p=new T.Vector3().setFromMatrixPosition(o.matrixWorld);
    if(['Anodized graphite','Machined edges','Smoked glass'].includes(name))return;
    function put(x,y,i,scale=1){
      const part=new T.Mesh(o.geometry,o.material);
      part.applyMatrix4(o.matrixWorld);part.scale.multiplyScalar(scale);
      part.position.set(X(x),Y(y),p.z*scale);part.userData.index=i;
      root.add(part);
    }
    if(['Bushing','Socket cavity','Graphite PVD','Satin nickel'].includes(name)){
      ports.forEach(([x,y],i)=>put(x,y,i));
    }else if(encoders)encoders.params.forEach(([x,y],i)=>put(x,y,i,encoders.scale));
    else if(width===750)rows.forEach(i=>put(cvRow.encoder,cy(i),i,.74));
  });
}
function display(scene,w,h,x,y,k=3){
  const s=surface(w,h,k);
  s.material.specularIntensity=w===237?.21:w>80?.14:.042;
  const mesh=coverGlass(w*mm,h*mm,s.material);
  mesh.position.set(X(x+w/2),Y(y+h/2),0);scene.add(mesh);
  return s;
}
function button(scene,x,y){
  const layer=(r,h,z,c)=>{
    const edge=Math.min(.18,h*.43);
    const profile=[[0,-h/2],[r+.08,-h/2],[r,h/2-edge],[r-edge*.3,h/2-edge*.24],[r-edge,h/2],[0,h/2]];
    const mesh=new T.Mesh(new T.LatheGeometry(profile.map(([r,y])=>new T.Vector2(r,y)),64),new T.MeshStandardMaterial({color:c,roughness:.43,metalness:.27}));
    mesh.rotation.x=Math.PI/2;mesh.position.set(X(x),Y(y),z);mesh.castShadow=true;scene.add(mesh);return mesh;
  };
  layer(3.21,.52,.25,0x080809);layer(2.83,1.3,1,0x343539);
  return layer(2.52,.23,1.73,0x4b4c50);
}
export async function prepare(racked=false){
  const [data,svg,logo,wasm]=await Promise.all([
    fetch('assets/3d/drift.json').then(r=>r.json()),new T.ImageLoader().loadAsync('assets/3d/Drift-dark.svg'),
    new T.ImageLoader().loadAsync('assets/signal-cult-dark.svg'),
    fetch('assets/3d/drift.wasm').then(r=>r.arrayBuffer()).then(b=>WebAssembly.instantiate(b)),
    document.fonts.load('13px Ox')
  ]);
  const engine=wasm.instance.exports;engine._initialize();
  const {panelNames,spec,buttons}=data;
  const front=print(data,svg,logo),rings=rows.map(()=>surface(44,44,6,false));
  const bases=[],depths=[],connected=[true,true,false,true,false,false,false,false];
  if(racked)connected.fill(false);
  let wire=null;
  const tracks=rows.map(i=>{
    const p=spec.map(s=>s[2]);
    p[0]=[90,75,92,68,85,62,90,74][i];p[8]=73+107*i;
    p[9]=[16,24,9,32,8,19,12,48][i];p[10]=[17,13,11,17,13,11,13,17][i];
    p[13]=i===1?1:0;
    return {start:0,end:0,volts:0,pitch:0,vel:0,hit:false,p,range:[-120,120],depth:[.29,-.36,0,.47,0,0,0,0],head:-1,phase:0,steps:0,mute:false};
  });
  const global=[1,BPM,0,2,30],limits=[[0,8],[20,300],[0,11],[0,13],[0,100]];
  let pressed=-1,selected=0,solo=-1,running=false,hold=false,fill=false,time=0;
  let screen,footer,registers,values,keys,redraw,markers;
  const ports=[...data.inputPlaces,[560,17]];
  for(const i of rows){
    ports.push([cvRow.input,cy(i)]);
    for(let j=0;j<5;j++)ports.push([595+32*j,cy(i)]);
  }
  function build(scene,model){
    const root=new T.Group();
    hardware(root,model,ports);plate(root,ports);
    keys=buttons.map(([x,y])=>button(scene,x,y));
    screen=display(scene,237,304,207,47,3);
    registers=[0,1].map(i=>display(scene,42,19,449+44*i,18));
    footer=display(scene,503,20,77,358,3);
    values=rows.map(i=>[display(scene,56,13,cvRow.caption-2,cy(i)+1),display(scene,i?76:49,15,455,cy(i)+1)]);
    return root;
  }
  function label(i,n){
    return i===10?data.ratios[n]:i===11?data.walks[n]:i===13?(n?'Track '+n:'Off'):String(n);
  }
  function globalLabel(i){
    const v=global[i];
    return [v?'CV '+v:'Poly','BPM '+v,data.keys[v],data.modes[v],'WT '+v][i];
  }
  const pages=editors({tracks,global,engine,data,rect,text,select:i=>selected=i,isRunning:()=>running,
    raw:(i,j)=>fit(engine.note(i,j,global[3],global[2],global[4]),tracks[i].range)});
  function sync(animated=false){
    pages.sync();
    for(const i of rows){
      const tr=tracks[i];
      tr.p.forEach((value,j)=>{
        const [lo,hi]=spec[j],base=(value-lo)/(hi-lo);
        const live=j<8&&connected[j]&&(!global[0]||global[0]===i+1);
        const v=live?clamp(base+tr.depth[j]*(wire?wire(7+j)*.1:lo<0?.46*Math.sin(time+j):.5+.45*Math.sin(time+j))):base;
        if(j===3)tr.gate=Math.round(lo+(hi-lo)*v);
        engine.setParam(i,j,fill&&j===0?100:Math.round(lo+(hi-lo)*v));
        if(i===selected&&j<8){
          if(animated&&!live)return;
          bases[j]=base;depths[j]=tr.depth[j];
          ring(rings[j],j,v,bases,depths,connected.map(c=>c&&(!global[0]||global[0]===i+1)));
          markers[j]();
        }
      });
    }
  }
  const wrap=n=>(n%12+12)%12;
  function fit(note,[low,high]){
    if(note===999)return note;
    if(note<low)note=low+wrap(note-low);
    else if(note>high)note=high-wrap(high-note);
    return note>=low&&note<=high?note:999;
  }
  function register(i){
    const v=tracks[selected].range[i];
    return v===(i?120:-120)?'Open':data.keys[wrap(v)]+(4+Math.floor(v/12));
  }
  function drawLanes(){
    const g=screen.ctx;
    if(pages.page){pages.draw(g,selected);screen.texture.needsUpdate=true;return}
    rect(g,0,0,237,304,'#060907',0);
    for(const i of rows){
      const tr=tracks[i],focus=selected===i,dim=tr.mute||(solo>=0&&solo!==i);
      g.save();g.translate(0,i*38);
      if(focus){rect(g,1,1,235,36,'#10302a',4);rect(g,1,5,3,28,mint)}
      if(i)rect(g,7,0,223,.5,'#363638');
      text(g,15,17,i+1,15,focus?mint:white,'center','monospace');
      if(tr.p[13])text(g,15,29,'<'+tr.p[13],8,mint);
      const n=tr.p[9],dx=163/n;
      for(let j=0;j<n;j++){
        const note=pages.note(i,j);
        const x=26+j*dx,y=note===999?29:19-Math.tanh(note/15)*14,head=j===tr.head;
        if(head)rect(g,x,4,dx*.8,30,'#20e6c155');
        if(note!==999)rect(g,x,y+3,dx*.8,Math.max(0,30-y),dim?'#20e6c10a':'#20e6c129');
        g.shadowColor=mint;g.shadowBlur=head?17:focus?7:3;
        rect(g,x,y,dx*.8,note===999?1:3,dim?'#235248':head?white:focus?mint:'#19b99c');
        g.shadowBlur=0;
      }
      [tr.mute,solo===i].forEach((on,k)=>{
        const x=203+20*k;
        rect(g,x-8,11,16,16,on?mint:'#2d3031',8);
        // Centre the visible ink, independent of the font baseline and side bearings.
        const glyph=k?'S':'M';
        g.font='9px Arial';g.textAlign='left';g.textBaseline='alphabetic';
        const m=g.measureText(glyph);
        g.fillStyle=on?dark:white;
        g.fillText(glyph,x+(m.actualBoundingBoxLeft-m.actualBoundingBoxRight)/2,
          19+(m.actualBoundingBoxAscent-m.actualBoundingBoxDescent)/2);
      });
      g.restore();
    }
    screen.texture.needsUpdate=true;
  }
  function refresh(){
    sync();drawLanes();
    const tr=tracks[selected];
    rows.forEach(i=>values[i].forEach((s,j)=>{
      const g=s.ctx,idx=i+j*8;
      g.fillStyle='#080b0c';g.fillRect(0,0,80,16);
      g.shadowColor=mint;g.shadowBlur=j?6:1;
      text(g,2,7,label(idx,tr.p[idx]),j?12:10,j?mint:white,'left','monospace',j?(i?73:46):52);
      s.texture.needsUpdate=true;
    }));
    registers.forEach((s,i)=>{
      rect(s.ctx,0,0,42,19,'#050607',0);
      text(s.ctx,21,10,register(i),11,tr.range[0]>tr.range[1]?'#ff5b53':register(i)==='Open'?'#bababa':mint,'center','monospace');
      s.texture.needsUpdate=true;
    });
    const g=footer.ctx;rect(g,0,0,503,20,'#141416',0);
    fields.forEach(([x,w],i)=>{
      rect(g,x-77,1,w,18,'#030504',3);text(g,x-77+w/2,10,globalLabel(i),11,mint,'center','monospace',w-3);
    });
    document.querySelector('#view').dataset.page=tabs[pages.page];
    tabs.forEach((s,i)=>{
      const on=pages.page===i;
      rect(g,311+i*32,1,31,18,on?mint:'#070808',3);text(g,326+i*32,10,s,8,on?dark:white);
    });
    footer.texture.needsUpdate=true;
    keys.forEach((b,i)=>{
      const on=[running,false,hold,fill,false,false][i]||pressed===i;
      b.material.emissive.setHex(on?0x20e6c1:0);b.position.z=on?1.58:1.73;
    });
    redraw();
  }
  let beats=0;
  function patch(source){
    wire=source;
    rows.forEach(i=>connected[i]=wire(7+i)!==null);
    if(markers)refresh();
  }
  function voltage(i,c){
    if(c===5)return running&&!hold&&beats%1<.25?10:0;
    const tr=tracks[i];
    if(c===0)return tr.pitch;
    if(c===2)return tr.volts;
    if(c===4)return tr.vel;
    if(!running||tr.head<0)return 0;
    if(c===3)return !hold&&tr.steps%tr.p[9]===0&&tr.phase<.5?10:0;
    const [src,,,depth]=tr.groove;
    const donor=tracks[src-1];
    const gate=(tr.gate??tr.p[3])+((donor?.gate??tr.p[3])-(tr.gate??tr.p[3]))*depth/100;
    const style=fill?tr.groove[4]:0;
    const hits=style===1?2:style===2?4:tr.cells[tr.head]?.hits||tr.play[4];
    const open=style===3?(tr.phase<.06||tr.phase>.1&&tr.phase<.1+gate*.008):(tr.phase*hits)%1<gate*.01;
    return tr.hit&&style!==4&&!tr.mute&&(solo<0||solo===i)&&open?10:0;
  }
  let lanesDirty=true;
  function tick(position,visible){
    if(!running||hold)return false;
    const previous=beats;
    beats=position;
    time=beats*60/BPM;
    const animated=connected.some(Boolean);
    if(animated)sync(true);
    for(let n=Math.floor(previous)+1;n<=beats;n++)if(pages.beat(n))refresh();
    tracks.forEach((tr,i)=>{
      const donor=tracks[tr.groove[0]-1];
      const swing=pages.swing+tr.play[1]+((donor?.play[1]??tr.play[1])-tr.play[1])*tr.groove[1]/100;
      const step=stepPosition(beats,engine.rate(tr.p[10]),swing);
      tr.phase=step-Math.floor(step);
      while(tr.steps<=step){
        tr.head=engine.advanceLine(i,tr.steps++);lanesDirty=true;
        tr.start=tr.end;tr.end=engine.driftTarget(i);
        const n=pages.note(i,tr.head);
        tr.hit=n!==999;
        if(tr.hit){tr.pitch=n/12;const v=pages.velocity(i,tr.head)*.1;tr.vel=v+((donor?.vel??v)-v)*tr.groove[2]/100}
      }
      tr.volts=engine.interpolateCV(tr.start,tr.end,tr.phase);
    });
    if(!visible)return false;
    const update=lanesDirty||animated||previous!==beats;
    if(lanesDirty){drawLanes();lanesDirty=false}
    return update;
  }
  function bind(canvas,camera,stop,update,stripes,offset=0){
    markers=stripes;redraw=update;
    const out=document.querySelector('#readout'),ray=new T.Raycaster();
    let active=null,hovering=false;
    function hit(e){
      const r=canvas.getBoundingClientRect();
      ray.setFromCamera(new T.Vector2((e.clientX-r.left)*2/r.width-1,1-(e.clientY-r.top)*2/r.height),camera);
      const at=z=>ray.ray.intersectPlane(new T.Plane(new T.Vector3(0,0,1),-z),new T.Vector3());
      const a=at(0),b=at(3.43);
      if(!a||!b)return;
      a.x-=offset;b.x-=offset;
      const x=a.x/mm+375,y=190-a.y/mm;
      const btn=buttons.findIndex(([u,v])=>Math.hypot(u-x,v-y)<11);
      if(btn>=0)return ['button',btn];
      if(y>2&&y<39&&x>=449&&x<535)return ['range',x<492?0:1];
      if(y>=358&&y<=378){
        if(x>=388&&x<580)return ['tab',Math.floor((x-388)/32)];
        const i=fields.findIndex(([u,w])=>x>=u&&x<u+w);
        if(i>=0)return ['global',i];
      }
      const i=Math.floor((y-47)/38);
      if(i<0||i>7)return;
      const dist=u=>Math.hypot(x-u,y-cy(i));
      if(x>=207&&x<444&&pages.page)return ['editor',0,pages.hit(x-207,y-47)];
      if(x>=207&&x<444)return [x>=420?'solo':x>=400?'mute':'lane',i];
      if(!racked&&dist(cvRow.input)<12)return ['jack',i];
      if(Math.hypot(b.x-X(cvRow.encoder),b.y-Y(cy(i)))<3.2||dist(cvRow.encoder)<9)return ['base',i];
      if(dist(cvRow.encoder)<16.5)return ['depth',i];
      if(x>=cvRow.caption-2&&x<cvRow.encoder-16)return ['base',i];
      if(x>=449&&x<535)return ['base',8+i];
    }
    function show(h){
      if(!h&&!hovering)return;
      hovering=!!h;out.dataset.owner='drift';out.hidden=!h;canvas.style.cursor='';
      if(!h)return;
      const [kind,i]=h,t=tracks[selected],v=t.p[i];
      const desc={tab:tabs[i],editor:h[2]?.title||tabs[pages.page],range:i<2?register(i):'',button:buttons[i]?.[2],global:globalLabel(i),lane:'Spur '+(i+1),
        solo:'Solo '+(i+1),mute:'Mute '+(i+1),jack:'CV '+(connected[i]?'trennen':'verbinden'),
        depth:panelNames[i]+' · Influence '+Math.round(t.depth[i]*100)+' %',
        base:panelNames[i]+' · '+label(i,v)};
      out.textContent=desc[kind];canvas.style.cursor=['depth','base','global','range'].includes(kind)?'ns-resize':'pointer';
      out.dataset.kind=kind;out.dataset.index=i;out.dataset.track=selected;
    }
    function transport(i){
      if(i===0){running=!running;if(running)tracks.forEach(t=>{if(t.head<0)t.phase=1})}
      if(i===1){beats=0;pages.reset()}
      if(i===1)tracks.forEach((tr,j)=>{tr.phase=running?1:0;tr.steps=0;tr.start=tr.end=tr.volts=tr.vel=tr.pitch=0;tr.hit=false;tr.head=-1;engine.rewindLine(j)});
      if(i===2)hold=!hold;
      if(i===3)fill=true;
      if(i===4||i===5)tracks.forEach((tr,j)=>{if((i===4||j===selected)&&!tr.lock){pages.remember(j);tr.p[8]=Math.floor(Math.random()*1000000)}});
      canvas.dataset.running=running;
      if(racked)document.querySelector('#run').setAttribute('aria-pressed',String(running));
      refresh();
    }
    function block(e){e.preventDefault();e.stopImmediatePropagation()}
    canvas.addEventListener('pointerdown',e=>{
      if(active){block(e);return}
      if(!e.isPrimary)return;
      const h=hit(e);if(!h||e.button!==0&&!(e.button===2&&h[0]==='editor'&&pages.page===5))return;
      stop();block(e);canvas.focus({preventScroll:true});canvas.setPointerCapture(e.pointerId);
      const [kind,i]=h,t=tracks[selected];
      active={h,id:e.pointerId,y:e.clientY,v:kind==='range'?t.range[i]:kind==='depth'?t.depth[i]*100:kind==='global'?global[i]:t.p[i]};
      if(kind==='tab')pages.change(i);
      if(kind==='editor'&&!h[2]?.adjust)h[2]?.click?.(e.button===2?-1:1);
      if(kind==='lane')selected=i;
      if(kind==='mute')tracks[i].mute=!tracks[i].mute;
      if(kind==='solo')solo=solo===i?-1:i;
      if(kind==='jack')connected[i]=!connected[i];
      if(kind==='button'){pressed=i;transport(i)}else refresh();
      show(h);
    },true);
    canvas.addEventListener('pointermove',e=>{
      if(!active){if(!e.buttons&&e.pointerType!=='touch')show(hit(e));return}
      block(e);if(active.id!==e.pointerId)return;
      const [kind,i]=active.h;
      if(kind==='editor'){
        const zone=active.h[2];
        if(zone?.adjust&&Math.abs(active.y-e.clientY)>3){
          active.dragged=true;
          zone.adjust(Math.round((active.y-e.clientY)/(e.shiftKey?9:2)));refresh();
        }
        if(pages.page===1&&zone?.title.startsWith('Step ')&&zone.y<214){
          const next=hit(e)?.[2];
          if(next?.title.startsWith('Step ')&&next.y<214&&next.title!==zone.title){
            next.click(1);active.h[2]=next;refresh();
          }
        }
        return;
      }
      if(!['depth','base','global','range'].includes(kind))return;
      if(kind==='base'&&i===8&&!active.dragged){pages.remember(selected);active.dragged=true}
      const [lo,hi]=kind==='range'?[-120,120]:kind==='depth'?[-100,100]:kind==='global'?limits[i]:spec[i];
      const diff=(active.y-e.clientY)/(e.shiftKey?10:1);
      const v=Math.max(lo,Math.min(hi,Math.round(active.v+diff*Math.max(.13,Math.min(2,(hi-lo)/180)))));
      if(kind==='depth')tracks[selected].depth[i]=v/100;
      if(kind==='base')tracks[selected].p[i]=v;
      if(kind==='global')global[i]=v;
      if(kind==='range')tracks[selected].range[i]=v;
      refresh();show(active.h);
    },true);
    for(const ev of ['pointerup','pointercancel','lostpointercapture'])canvas.addEventListener(ev,e=>{
      if(!active||active.id!==e.pointerId)return;
      block(e);
      if(e.type==='pointerup'&&active.h[2]?.adjust&&!active.dragged){
        active.h[2].click?.(e.button===2?-1:1);refresh();
      }
      active=null;
      if(pressed!==-1){pressed=-1;fill=false;refresh()}
      if(canvas.hasPointerCapture(e.pointerId))canvas.releasePointerCapture(e.pointerId);
      show(e.pointerType==='touch'?null:hit(e));
    },true);
    canvas.addEventListener('pointerleave',()=>{if(!active)show(null)});
    canvas.addEventListener('dblclick',e=>{
      const h=hit(e);if(!h)return;
      block(e);const [kind,i]=h;
      if(kind==='range')tracks[selected].range[i]=i?120:-120;
      if(kind==='depth')tracks[selected].depth[i]=1;
      if(kind==='base')tracks[selected].p[i]=i===8?73+107*selected:spec[i][2];
      refresh();show(h);
    },true);
    window.addEventListener('keydown',e=>{
      if(e.code==='Space'&&!e.repeat&&!document.querySelector('dialog').open&&['CANVAS','BODY'].includes(e.target.tagName)){
        e.preventDefault();transport(0);
      }
    });
    if(racked)document.querySelector('#run').onclick=()=>transport(0);
    canvas.dataset.running='false';refresh();
    return ()=>show(null);
  }
  function preview(stripes){
    markers=stripes;redraw=()=>{};running=true;
    tracks.forEach(t=>t.phase=1);
    refresh();
  }
  return {get screen(){return screen},bases,rings,front,build,bind,tick,voltage,patch,preview,names:panelNames};
}
