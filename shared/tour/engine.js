import {coverGlass} from './glass.js';
import {createTransport,monitorPulse} from './transport.js';
import {fractalEncoders,tempoEncoder,linkDisplays,videoDisplays} from './panel-oled.js';
import {MeshoptDecoder} from 'meshoptimizer';
import * as T from 'three';
import {HDRLoader} from 'three/addons/loaders/HDRLoader.js';
import {GLTFLoader} from 'three/addons/loaders/GLTFLoader.js';
import {loadPatina} from './patina.js';
import {sceneTools} from './scene.js';
import {prepare,hardware,plate,videoTitle} from './drift.js';
import {bases,patchInputs,displays,displayUploads} from './oled.js';

import {wire} from './rack.js';
import {center,capY,cvJack,dials} from './encoders.js';
import controlLayout from '../../audio/docs/filtercult/control.json';
import filterLayout from '../../audio/docs/filtercult/panel.json';
import {cableFocusPass} from './cable-focus.js';

const v=(...args)=>new T.Vector3(...args),mm=5.08/15;
function group(parent,x=0,y=0,z=0){
  const g=new T.Group();g.position.set(x,y,z);parent.add(g);return g;
}
function part(parent,shape,mat,x,y,z){
  const mesh=new T.Mesh(shape,mat);mesh.position.set(x,y,z);parent.add(mesh);
  mesh.castShadow=true;mesh.receiveShadow=true;return mesh;
}

async function linkUnits(link,model,assemble){
  const layouts=await (await fetch('assets/3d/link-layout.json')).json();
  // The Receive capture already includes the labelled keys and LED lenses.
  // Modulate only the glow on the existing channel-one lens.
  const halo=document.createElement('canvas');halo.width=halo.height=64;
  const glow=halo.getContext('2d'),gradient=glow.createRadialGradient(32,32,0,32,32,32);
  gradient.addColorStop(0,'#ffffff');gradient.addColorStop(.26,'#ffffffaa');gradient.addColorStop(1,'#ffffff00');
  glow.fillStyle=gradient;glow.fillRect(0,0,64,64);
  let clock,session;
  const indicator=new T.MeshBasicMaterial({color:0x6491ff,map:new T.CanvasTexture(halo),
    transparent:true,blending:T.AdditiveBlending,depthWrite:false});
  const graphite=new T.MeshStandardMaterial({color:0x38383c,roughness:.48});
  const images=await Promise.all(layouts.map(({model})=>
    new T.ImageLoader().loadAsync('assets/3d/'+model.toLowerCase()+'-dark.webp')));
  for(const [index,{model:name,width,ports,params}] of layouts.entries()){
    const unit=group(link,{Send:68,Receive:-68,Session:0}[name]);
    unit.name=name;
    const img=images[index];
    const ink=document.createElement('canvas');ink.width=img.width;ink.height=img.height;
    const ctx=ink.getContext('2d',{willReadFrequently:true});ctx.scale(2,2);ctx.drawImage(img,0,0,width,380);
    // Replace the Rack capture's flat hardware with the shared physical parts.
    function clear(x,y,r,offset){
      const pixel=ctx.getImageData(Math.round(2*(x+offset)),Math.round(2*y),1,1).data;
      ctx.fillStyle='rgb('+pixel.slice(0,3).join(',')+')';
      ctx.beginPath();ctx.arc(x,y,r,0,Math.PI*2);ctx.fill();
    }
    for(const [x,y] of ports)clear(x,y,13.2,14);
    for(const x of [7.5,width-7.5])for(const y of [7.5,372.5])clear(x,y,7.3,x<10?9:-9);
    const root=new T.Group();
    const tempo=name==='Session'?tempoEncoder(width):null;
    if(tempo){
      ctx.fillStyle='#19191b';
      ctx.fillRect(15,216,87,29);
      ctx.fillStyle='#ddd';ctx.font='10px Ox';
      ctx.fillText('\u2212',30,234);ctx.fillText('+',82,234);
    }
    hardware(root,model,ports,width,false,tempo);plate(root,ports,width);
    const tick=linkDisplays(unit,img,name,width,mm);
    assemble(unit,root,new T.CanvasTexture(ink),tempo||{width},true,true);
    if(tick){clock=tick;session=unit}
    const X=x=>(x-width/2)*mm,Y=y=>(190-y)*mm;
    for(const [x,y] of params){
      if(tempo&&y===231)continue;
      if(y>270){
        part(unit,new T.BoxGeometry(3.2,2.4,1.9),graphite,X(x),Y(y),1);
      }else{
        const radius=y>200?2.54:2.9;
        part(unit,new T.CylinderGeometry(radius,radius+.16,1.8,42),graphite,X(x),Y(y),1).rotation.x=Math.PI/2;
      }
    }
    if(name==='Receive'){
      const light=part(unit,new T.PlaneGeometry(5,5),indicator,X(118.75),Y(59),.045);
      light.castShadow=light.receiveShadow=false;
    }
  }
  return {indicator,clock,session};
}

// Project the panel controls through the same camera as the moving rack.
function sessionControls(canvas,camera,press){
  const buttons=[['RUN',81,142,30,30],['RST',81,180,30,30],['LAUNCH',62,284,90,42]];
  const targets=buttons.map(([name,x,y,width,height],index)=>{
    const button=document.createElement('button');
    button.type='button';
    button.hidden=true;
    button.className='session-control';
    button.setAttribute('aria-label','Session '+name);
    button.onclick=()=>press(index);
    canvas.after(button);
    return {button,center:v((x-105)*mm,(190-y)*mm,1.9),width,height};
  });
  const point=v(),edge=v();
  return (unit,w,h)=>{
    for(const {button,center,width,height} of targets){
      if(!unit){button.hidden=true;continue}
      point.copy(center).applyMatrix4(unit.matrixWorld).project(camera);
      edge.copy(center);edge.x+=mm;
      edge.applyMatrix4(unit.matrixWorld).project(camera);
      const scale=Math.abs(edge.x-point.x)*w/2;
      const x=(1+point.x)*w/2,y=(1-point.y)*h/2;
      button.hidden=x<0||x>w||y<0||y>h;
      if(button.hidden)continue;
      button.style.width=Math.max(24,width*scale)+'px';
      button.style.height=Math.max(24,height*scale)+'px';
      button.style.transform='translate('+x+'px,'+y+'px) translate(-50%,-50%)';
    }
  };
}

export async function build(state){
  const {canvas,small,pause,ease,clamp,fallback,stops}=state;
  const theme=getComputedStyle(canvas);
  const cable=product=>wire(cords,true,theme.getPropertyValue('--sc-'+product).trim());
  let quality=1,frames=0,total=0;

  const renderer=new T.WebGLRenderer({canvas,alpha:true,antialias:true});
  renderer.shadowMap.enabled=true;renderer.shadowMap.autoUpdate=false;
  renderer.shadowMap.type=T.PCFSoftShadowMap;
  const camera=new T.PerspectiveCamera(24,1,1,4000),scene=new T.Scene();
  const [gltf,seq,filter,front,controlFront,hdr,finish]=await Promise.all([
    state.loadModel().then(bytes=>new GLTFLoader().setMeshoptDecoder(MeshoptDecoder).parseAsync(bytes,'assets/3d/')),prepare(true),displays(),
    new T.TextureLoader().loadAsync('assets/3d/front.webp?v=4'),new T.TextureLoader().loadAsync('assets/3d/control.webp?v=1'),new HDRLoader().loadAsync('assets/3d/studio.hdr'),
    loadPatina().catch(error=>{console.warn('Using clean panels',error);return null})
  ]);
  const {assemble,studio}=sceneTools({rack:true,finish});
  studio(renderer,scene,hdr);
  const model=gltf.scene,panels=group(scene),cords=group(scene);
  const drift=group(panels,-69,49),cult=group(panels,106,-49,28);
  seq.preview(assemble(drift,seq.build(drift,model),seq.front,seq,true));
  patchInputs(i=>i===1?seq.voltage(0,2):null);
  const control=group(cult,-(filterLayout.width+controlLayout.width)*mm/2,0,0);
  const [sx,sy,sw,sh]=filterLayout.screen;
  const filterGlass=coverGlass(sw*mm,sh*mm,filter.screen.material);
  filterGlass.position.set((sx+sw/2-filterLayout.width/2)*mm,(190-sy-sh/2)*mm,0);
  cult.add(filterGlass);
  for(const [parent,layout,texture] of [[cult,filterLayout,front],[control,controlLayout,controlFront]]){
    const root=new T.Group(),ports=layout.ports.map(({x,y})=>[x,y]);
    plate(root,ports,layout.width);
    hardware(root,model,ports,layout.width);
    parent.name=layout.model;
    assemble(parent,root,texture,{width:layout.width},false,parent===control);
  }
  // The face diameter varies. The shaft height, bevel width and pointer stay constant.
  const graphite=new T.MeshStandardMaterial({color:0x28292b,metalness:.65,roughness:.36});
  const edge=new T.MeshStandardMaterial({color:0x8e9094,metalness:.86,roughness:.32});
  const index=new T.MeshStandardMaterial({color:0xf8f8f6,emissive:0x555555});
  for(const {id:i,radius,track} of dials){
    const dial=group(cult,center(i),capY(i),0),r=radius*mm;
    const disk=new T.CircleGeometry((track+2.6)*mm,80);
    const uv=disk.attributes.uv;
    for(let n=0;n<uv.count;n++)uv.setY(n,1-uv.getY(n));
    const ring=new T.Mesh(disk,filter.rings[i].material);
    ring.position.z=.06;dial.add(ring);
    function cap(top,bottom,h,z,mat){
      const m=new T.Mesh(new T.CylinderGeometry(top,bottom,h,80),mat);
      m.rotation.x=Math.PI/2;m.position.z=z;m.castShadow=true;dial.add(m);
    }
    cap(r,r,4.35,2.175,graphite);
    cap(r-.23,r,.23,4.465,edge);
    cap(r-.23,r-.23,.08,4.62,graphite);
    const angle=(bases[i]-.5)*5.1,len=Math.min(3.2,r*.54);
    const mark=new T.Mesh(new T.BoxGeometry(.52,len,.06),index);
    mark.rotation.z=-angle;
    mark.position.set((r-.4-len/2)*Math.sin(angle),(r-.4-len/2)*Math.cos(angle),4.68);
    dial.add(mark);
  }
  finish?.(seq.screen.material,'Drift',237,true);
  finish?.(filter.screen.material,'Filter',sw,true);
  const upload=displayUploads(renderer,[seq.screen,filter.screen,filter.rings[1]]);
  const audio=cable('audio'),a=drift.position.clone().add(v(284*mm,124*mm,0)),b=cult.position.clone().add(v(...cvJack(1),0));
  audio.shape(a,b,2,false,0,[a.clone().add(v(0,-2,14)),v(21,61,42),v(-1,-13,82),v(-2,-46,90),v(5,-62,89),b.clone().add(v(-20,-48,55)),b.clone().add(v(-7,-36,44)),b.clone().add(v(0,-15,34)),b.clone().add(v(0,-2,26))]);
  let playing=false,linkPanel,encoders,videoTask,linkTask,monitorGlass;
  const videoPanels=group(panels),videoCable=cable('video');
  const clip=document.createElement('video');
  const pointOnPanel=(x,y)=>v((x-630)*mm,(190-y)*mm,0);
  async function loadVideo(){
    const video=group(videoPanels,444,-56);
    const [layout,fractalImage,monitorImage,still]=await Promise.all([
      fetch('assets/3d/fractal-layout.json').then(r=>r.json()),
      new T.ImageLoader().loadAsync('assets/3d/fractal-dark.webp'),
      new T.ImageLoader().loadAsync('assets/3d/monitor-dark.webp'),
      new T.TextureLoader().loadAsync('assets/3d/bulb.jpg')
    ]);
    const fractalRoot=new T.Group();
    const panel=document.createElement('canvas');panel.width=2520;panel.height=760;
    const paint=panel.getContext('2d',{willReadFrequently:true});
    paint.drawImage(fractalImage,0,0);
    paint.scale(2,2);
    videoTitle(paint,'fractal');
  
    function erase(x,y,r,offset){
      const sample=paint.getImageData(2*(x+offset),2*y,1,1).data;
      paint.fillStyle='rgb('+sample.slice(0,3).join(',')+')';
      paint.beginPath();paint.arc(x,y,r,0,Math.PI*2);paint.fill();
    }
    for(const [x,y] of layout.ports)erase(x,y,y>280?11.2:12.4,13);
    for(const x of [7.5,1252.5])for(const y of [7.5,372.5])erase(x,y,7.3,x<10?9:-9);
    plate(fractalRoot,layout.ports,layout.width);
    encoders=fractalEncoders(layout);
    for(const [x,y] of layout.params)erase(x,y,13.4,-14);
    hardware(fractalRoot,model,layout.ports,layout.width,false,encoders);
    video.name='Fractal';
    videoDisplays(video,fractalImage,mm);
    assemble(video,fractalRoot,new T.CanvasTexture(panel),encoders,true,true);
    // Real Mandelbulb motion study from the Video manual, with a matching still.
    clip.loop=true;clip.muted=true;clip.playsInline=true;
    clip.src='assets/3d/bulb.webm';clip.preload='auto';
    const picture=new T.VideoTexture(clip);picture.colorSpace=T.SRGBColorSpace;
    still.colorSpace=T.SRGBColorSpace;
    // Keep the picture self-lit while the cover glass reflects the studio.
    const glass=new T.MeshStandardMaterial({
      // Sample the softer studio reflection prefiltered at load time by PMREM.
      // Dither the dark gradients without filtering the emissive video.
      color:0x010102,roughness:.215,metalness:0,dithering:true,
      envMap:scene.environment,envMapRotation:scene.environmentRotation,envMapIntensity:.053,
      emissive:0xffffff,emissiveMap:still
    });
    clip.addEventListener('playing',()=>{
      if(glass.emissiveMap!==picture){
        glass.emissiveMap=picture;
        glass.needsUpdate=true;
      }
    });
  
    const monitor=group(videoPanels,574,70,37),monitorRoot=new T.Group();
    const face=document.createElement('canvas');face.width=720;face.height=760;
    const g=face.getContext('2d',{willReadFrequently:true});
    g.drawImage(monitorImage,0,0);
    g.scale(2,2);
    videoTitle(g,'monitor');
    g.fillStyle='#080809';g.fillRect(15,61,330,217);
    for(const [x,y,r] of [[31,306,13],[7.5,7.5,7.5],[352.5,7.5,7.5],[7.5,372.5,7.5],[352.5,372.5,7.5]]){
      const sample=g.getImageData(2*(x+(x<180?14:-14)),2*y,1,1).data;
      g.fillStyle='rgb('+sample.slice(0,3).join(',')+')';
      g.beginPath();g.arc(x,y,r,0,Math.PI*2);g.fill();
    }
    plate(monitorRoot,[[31,306]],360);hardware(monitorRoot,model,[[31,306]],360);
    monitor.name='Monitor';
    videoDisplays(monitor,monitorImage,mm);
    part(monitor,new T.TorusGeometry(4.21,.39,16,96),new T.MeshStandardMaterial({color:0xe5334b}),-149*mm,-116*mm,.43);
    finish?.(glass,'Monitor',335,true);
    const monitorScreen=coverGlass(335*mm,335*mm*9/16,glass,{flip:false});
    monitorScreen.position.y=20.5*mm;
    monitorScreen.receiveShadow=true;monitor.add(monitorScreen);
    assemble(monitor,monitorRoot,new T.CanvasTexture(face),{width:360},true,true);
    const output=pointOnPanel(1037,306).add(video.position);
    const input=v(-149*mm,-116*mm,0).add(monitor.position);
    videoCable.shape(output,input,7,false,0,[output.clone().add(v(0,-5,20)),
      v(548,-113,75),v(509,-73,108),v(510,11,101),input.clone().add(v(0,-4,33))]);
    picture.center.set(.5,.5);
    still.center.set(.5,.5);
    // Three uses a different decoder for a video texture than for the poster.
    glass.emissiveMap=picture;
    compileViews(monitorScreen);
    glass.emissiveMap=still;
    glass.needsUpdate=true;
    compileViews(videoPanels);
    monitorGlass=glass;
    dirty=renderer.shadowMap.needsUpdate=true;
  }
  async function loadLink(){
    const link=group(panels,870);
    linkPanel=await linkUnits(link,model,assemble);
    compileViews(link);
    dirty=renderer.shadowMap.needsUpdate=true;
  }
  const cv=cable('link'),send=v(802+62*mm,124*mm,0),palette=pointOnPanel(1130,128.125).add(v(444,-56,0));
  cv.shape(palette,send,2,false,0,[palette.clone().add(v(0,-6,16)),v(630,-91,60),v(706,-106,74),v(774,-65,67),v(804,-29,58),send.clone().add(v(-3,-13,36))]);
  const focus=cableFocusPass(renderer,scene,camera,cords,[panels]);
  let w,h,dirty=true;
  function resize(){
    w=canvas.clientWidth;h=canvas.clientHeight;
    const mobile=small.matches;
    if(!w||!h)return;
    renderer.setPixelRatio(quality*Math.min(mobile?1.6:2,devicePixelRatio,Math.sqrt((mobile?950000:2600000)/(w*h))));
    renderer.setSize(w,h,false);dirty=true;
  }
  resize();new ResizeObserver(resize).observe(canvas);
  // The Session display and encoder sit at different depths in this oblique view.
  const bpmReadout=v(870+(50-105)*mm,(190-82)*mm,.055);
  const tempoCap=v(870+(59-105)*mm,(190-231)*mm,4.67*.74);
  const arrival=stops[1]+.80,release=stops[2]-.26;
  const pullAt=p=>ease((p-arrival-.25)/.29);
  // Positions follow the same curves used for the rendered cables.
  function shot(p,progress){
    const mobile=small.matches;
    const views=[
      [mobile?6:0,0,12,mobile?472:754,mobile?630:410,.715,.49,.43,-.23,-.09],
      [466,-2,6,mobile?443:810,mobile?656:407,.708,.49,.52,-.17,-.065],
      [870,0,0,mobile?231:432,mobile?358:212,.704,.49,.27,-.11,-.075]
    ];
    const i=Math.min(1,Math.floor(p)),f=p-i;
    const lerp=(a,b,t)=>a.map((x,j)=>j===3||j===4?x*(b[j]/x)**t:T.MathUtils.lerp(x,b[j],t));
    if(progress<stops[0]){
      const display=[-73,77,6,mobile?129:224,mobile?176:129,.54,.49,.65,-.18,-.08];
      return lerp(display,views[0],ease(progress/stops[0]));
    }
    const monitor=[574,67,36,mobile?142:230,mobile?258:156,.5,.5,.24,-.14,-.07];
    if(progress>=stops[0]+1 && progress<stops[1]){
      return lerp(monitor,views[1],ease((progress-stops[0]-1)/(stops[1]-stops[0]-1)));
    }
    const t=clamp((f-.32)/.36);
    const ramp=.22;
    const startSpeed=r=>ramp*((r/ramp)**3-.5*(r/ramp)**4);
    const u=(t<ramp?startSpeed(t):t>1-ramp?1-ramp-startSpeed(1-t):t-ramp/2)/(1-ramp);
    const point=audio.path.getPointAt(u);
    const turn=Math.cos(Math.PI*u);
    const close=[point.x,point.y,point.z-7*turn**2,mobile?65:125,mobile?115:79,.5,.5,.47*turn,-.27,-.11*turn];
    const start=i?monitor
      :[-15,80,11,mobile?115:157,mobile?192:90,.5,.5,.69,-.18,-.08];
    const end=i?[808,37,11,mobile?57:100,mobile?98:68,.5,.5,-.4,-.23,.035]
      :[b.x+17,b.y,b.z+6,mobile?56:101,mobile?95:64,.5,.5,-.32,-.21,.06];
    if(progress>=arrival){
      const readout=[865,14,1,mobile?83:120,mobile?139:88,.5,.5,-.14,-.65,.055];
      const tempo=[857,5,2,mobile?69:100,mobile?118:80,.5,.5,.06,-.62,-.025];
      if(progress<arrival+.24)return lerp(end,readout,ease((progress-arrival)/.24));
      if(progress<release)return lerp(readout,tempo,pullAt(progress));
      return lerp(tempo,views[2],ease((progress-release)/(stops[2]-release)));
    }
    if(i===1){
      const port=[613,-35,7,mobile?73:119,mobile?119:75,.5,.5,.32,-.17,.055];
      if(f<.235)return lerp(views[i],start,ease(f/.235));
      if(f<.52)return lerp(start,port,ease((f-.315)/.205));
      if(f<.56)return port;
      const along=ease((f-.56)/.17),pt=cv.path.getPointAt(along);
      const ride=[pt.x,pt.y,pt.z,mobile?75:132,mobile?115:80,.5,.5,.32-.72*along,-.23,.035];
      if(f<.65)return lerp(port,ride,ease((f-.56)/.055));
      return lerp(ride,end,ease((f-.685)/.045));
    }
    if(f<.20)return lerp(views[i],start,ease(f/.20));
    if(f<.5)return lerp(start,close,ease(t/.27));
    if(f<.70)return lerp(close,end,ease((t-.8)/.2));
    const overview=[106,-49,28,183,181,.5,.5,-.105,-.055,.01];
    if(f<.80)return lerp(end,overview,ease((f-.70)/.10));
    const crossing=ease((f-.80)/.20);
    const frame=lerp(overview,monitor,crossing);
    // Pull back between racks so the sideways move does not skim the panels.
    const lift=1+2.6*Math.sin(Math.PI*crossing)**2;
    frame[3]*=lift;frame[4]*=lift;
    return frame;
  }
  // The focus pass uses linear output, unlike the default sRGB framebuffer.
  // Compile both variants together so the first focus pull never links on demand.
  const warmTarget=new T.WebGLRenderTarget(1,1,{colorSpace:T.SRGBColorSpace});
  function compileViews(root){
    renderer.setRenderTarget(warmTarget);
    try{
      renderer.compile(root,camera,scene);
    }finally{
      renderer.setRenderTarget(null);
    }
    return renderer.compileAsync(root,camera,scene);
  }
  const ready=compileViews(scene);
  // The first camera angle crops most of Filter Cult. Upload both panels
  // before scrolling brings their large print and AO textures into view.
  panels.traverse(({material})=>{
    if(material?.aoMap){
      renderer.initTexture(material.map);
      renderer.initTexture(material.aoMap);
    }
  });
  await ready;
  const transport=createTransport(),layer=createPanelLayer();
  const controls=sessionControls(canvas,camera,layer.press);
  let caption='';
  document.addEventListener('visibilitychange',()=>transport(performance.now(),false));
  let lastPaint=0,last=0,time=0,old=-1,warm=false;
  function draw(now){
    if(canvas.closest('.offline')){controls(null);layer.tick(0,false);clip.pause();warmTarget.dispose();renderer.dispose();return}
    const {active,position:progress}=state;
    const position=clamp(progress-stops[0])+clamp(progress-stops[1]);
    requestAnimationFrame(draw);
    if(active && position>.12)videoTask??=loadVideo().catch(fallback);
    if(active && position>1.10)linkTask??=loadLink().catch(fallback);
    const dt=Math.min(.07,(now-last)/1000);last=now;
    const moving=!pause.classList.contains('still');
    const running=active&&moving&&!document.hidden&&w>0&&h>0;
    const beat=transport(now,running);
    const next=layer.tick(beat,running);
    if(!running)controls(null);
    if(next!==caption){caption=next;dirty=true}
    const watch=!!monitorGlass&&active&&moving&&!document.hidden&&Math.abs(position-1)<.52;
    if(watch!==playing){
      playing=watch;
      if(watch)clip.play().catch(()=>{});else clip.pause();
    }
    if(document.hidden||!active||!w||!h)return;
    if(moving&&warm&&dt>0){
      total+=dt;
      if(++frames===45){
        const avg=total/frames;
        const q=avg>.031?Math.max(.65,quality-.15):avg<.019?Math.min(1,quality+.05):quality;
        if(q!==quality){quality=q;resize()}
        frames=total=0;
      }
    }
    if(moving){
      time+=dt;
      // Cap ambient motion at 30 Hz while leaving camera travel at display rate.
      if(old===progress&&!dirty&&now-lastPaint<32)return;
      const modulation=.5+.44*Math.sin(time*1.65);
      if(encoders&&position>.81&&position<1.78)encoders.animate(modulation);
      if(linkPanel&&position>1.46)linkPanel.indicator.opacity=.08+modulation*.65;
      // Swing the studio around world Z, preserving its original Y alignment.
      const tilt=T.MathUtils.degToRad(15)*Math.sin(2*Math.PI*time/10);
      scene.environmentRotation.set(0,scene.environmentRotation.y,tilt,'ZYX');
      monitorGlass?.envMapRotation.copy(scene.environmentRotation);
      dirty=true;
    }
    // Keep the sequencer advancing across chapters. Only paint visible OLEDs.
    const showAudio=position<.99;
    if(seq.tick(beat,showAudio)){
      filter.plot(time);
      dirty=true;
    }
    if(linkPanel&&position>1.46)linkPanel.clock(layer.position,caption,layer.speed,layer.feedback);
    if(old===progress&&!dirty)return;
    // Keep each patch intact through the wide crossing. Retire it only
    // inside the next close-up, when both sockets have left the frame.
    drift.visible=cult.visible=audio.group.visible=showAudio;
    videoPanels.visible=videoCable.group.visible=!!monitorGlass&&position>.38&&position<1.79;
    cv.group.visible=!!monitorGlass&&position>.38;
    if(monitorGlass&&Math.abs(position-1)<.52){
      // Animate only the luminous picture. The glass follows the studio independently.
      const pulse=monitorPulse(beat);
      monitorGlass.emissiveMap.repeat.setScalar(1/(1+.095*pulse));
      monitorGlass.emissiveIntensity=1+.24*pulse;
    }
    lastPaint=now;old=progress;dirty=false;
    const f=position%1;
    const approach=Math.max(1-ease(progress/stops[0]),1-ease(Math.abs(progress-stops[0]-1)/.54));
    const depart=ease((progress-release)/(stops[2]-release));
    const travel=progress>=arrival?1-depart:Math.max(approach,ease((.46-Math.abs(f-.5))/.16));
    let [x,y,z,width,height,u,anchorY,yaw,pitch,roll]=shot(position,progress);
    if(small.matches){u=.5;anchorY=.32+travel*.18}
    const distance=Math.max(width*h/w,height)/(2*Math.tan(Math.PI/15));
    const target=v(x,y,z);
    yaw+=.032*Math.sin(time*.4)*(1-travel);
    camera.position.copy(target).add(v(0,0,distance).applyEuler(new T.Euler(-pitch,yaw,0,'YXZ')));
    camera.up.set(0,1,0);camera.lookAt(target);camera.rotateZ(roll);
    camera.near=Math.max(5,distance-320);camera.far=distance+1200;
    camera.setViewOffset(w,h,(.5-u)*w,(.5-anchorY)*h,w,h);
    const leftFade=37+8*(1-ease(Math.abs(position-1)/.15));
    canvas.style.maskImage=small.matches?'linear-gradient(transparent 6%,black 14%,black '+(47+travel*34)+'%,transparent '+(56+travel*37)+'%)':'linear-gradient(90deg,transparent '+(leftFade-55*travel)+'%,black '+(49-49*travel)+'%,black 95%,transparent)';
    upload();
    if(!warm){
      renderer.shadowMap.needsUpdate=true;
      warm=true;
    }
    const aperture=ease((.4-Math.abs(f-.5))/.1)*(position<1?1-ease((f-.71)/.085):ease((f-.535)/.075));
    if(progress>=arrival&&depart<.997){
      const enter=ease((progress-arrival)/.24);
      const targetDepth=v(802,42,1).lerp(bpmReadout,enter).lerp(tempoCap,pullAt(progress));
      camera.updateMatrixWorld();
      focus((1+.16*enter)*(1-depart),-targetDepth.applyMatrix4(camera.matrixWorldInverse).z,1);
    }else if(aperture>.005){
      const first=position<1;
      const panel=f<.5?(first?v(-73,77,1):v(623,-35,1)):(first?v(106+center(1),-49+capY(1),30):v(802,42,1));
      const plug=(f<.5?(first?a:palette):(first?b:send)).clone();plug.z+=15;
      const pull=1-ease((f-.20)/.12)+ease((f-.68)/.12);
      camera.updateMatrixWorld();
      const depth=p=>-p.applyMatrix4(camera.matrixWorldInverse).z;
      const plugDepth=T.MathUtils.lerp(distance,depth(plug),ease((Math.abs(f-.5)-.085)/.095));
      focus(aperture,T.MathUtils.lerp(plugDepth,depth(panel),pull),pull);
    }
    else renderer.render(scene,camera);
    if(linkPanel)controls(running&&progress>=arrival?linkPanel.session:null,w,h);
    const waiting=position>1.46 ? !linkPanel : position>.54 && !monitorGlass;
    state.pending(waiting);
    canvas.classList.add('loaded');
  }
  requestAnimationFrame(draw);
}

// Optional layer. No audio device is held open during the tour.
function createPanelLayer(){
  let mod,context,start,previous=0,label='';
  let position=0,speed=0,target=0,origin=0;
  const travel=3,settle=.45,confirm=.45;
  const feedback={count:0,since:0};
  fetch('assets/3d/texture.wasm?v=4').then(r=>r.arrayBuffer())
    .then(bytes=>WebAssembly.instantiate(bytes))
    .then(({instance})=>{mod=instance.exports}).catch(()=>{});
  function stop(){
    start=undefined;
    target=speed=0;
    feedback.count=0;
    mod?.press(-1);
    previous=0;
    label='';
    if(context)context.close().catch(()=>{});
    context=null;
  }
  document.addEventListener('visibilitychange',()=>{if(document.hidden)stop()});
  window.addEventListener('pagehide',stop);
  function play(destination=0){
    if(navigator.userActivation&&!navigator.userActivation.hasBeenActive)return;
    if(!destination){feedback.count=0;mod.press(-1)}
    try{
      const ctx=context=new AudioContext();
      const source=ctx.createBufferSource();
      const buffer=ctx.createBuffer(mod.channels(),mod.count(),mod.rate());
      for(let channel=0;channel<buffer.numberOfChannels;channel++){
        const ptr=mod.render(channel);
        buffer.copyToChannel(new Float32Array(mod.memory.buffer,ptr,buffer.length),channel);
      }
      source.buffer=buffer;
      source.connect(ctx.destination);
      source.onended=()=>{if(ctx===context)stop()};
      ctx.resume().then(()=>{
        if(ctx!==context)return;
        if(document.hidden||ctx.state!=='running')return stop();
        target=destination;
        origin=position<target-64?position:0;
        start=ctx.currentTime+(target?confirm+travel+settle:0);
        source.start(start);
      }).catch(()=>{if(ctx===context)stop()});
      // Never replay a blocked cue on an unrelated gesture later.
      setTimeout(()=>{if(ctx===context&&start===undefined)stop()},500);
    }catch{stop()}
  }
  function press(key){
    if(!mod||context||document.hidden)return;
    feedback.count=mod.press(key);
    feedback.since=performance.now();
    const destination=mod.destination(feedback.count);
    if(destination)play(destination);
  }
  function tick(beat,running){
    position=beat;
    speed=0;
    if(!running){
      if(context||feedback.count)stop();
      return '';
    }
    if(!mod)return '';
    if(mod.update(beat)&&!context)play();
    if(start===undefined)return '';
    const seconds=context.currentTime-start;
    if(target){
      // Follow the audio clock, leaving the sequencer on its original timeline.
      const t=Math.min(1,Math.max(0,1+(seconds+settle)/travel));
      if(t>0)feedback.count=0;
      position=origin+(target-origin)*t*t*(3-2*t);
      speed=Math.round((target-origin)*3*t*(1-t)/travel);
    }
    const ptr=mod.frame(seconds);
    if(ptr!==previous){
      previous=ptr;
      label='';
      if(ptr){
        for(const byte of new Uint8Array(mod.memory.buffer,ptr,16)){
          if(!byte)break;
          label+=String.fromCharCode(byte^93);
        }
      }
    }
    return label;
  }
  return {press,tick,feedback,get position(){return position},get speed(){return speed}};
}
