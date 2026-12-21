import {BPM} from './transport.js';
import * as T from 'three';
import {surface,ring} from './oled.js';

// Fractal has one patched control. Only that ring needs texture uploads during playback.
export function fractalEncoders(layout){
  const bases=layout.params.map(p=>p[2]);
  const live=layout.params.findIndex(([x,y])=>x===1161&&y===128.125);
  const depths=bases.map((_,i)=>i===live ? .38 : 0);
  const connected=depths.map(Boolean);
  const atlas=surface(44*8,44*6,4),rings=[];
  const palette={accent:'#e5334b',lit:'#ffb2b9',track:'#55232b',arcColor:'#ff485c'};
  rings[live]=surface(44,44,5);
  function animate(value){
    ring(rings[live],live,bases[live]+depths[live]*value,bases,depths,connected,palette);
  }
  animate(.5);
  let tile=0;
  bases.forEach((base,i)=>{
    if(i===live)return;
    const g=atlas.ctx;
    g.save();
    g.translate(tile%8*44,Math.floor(tile/8)*44);
    g.beginPath();g.rect(0,0,44,44);g.clip();
    ring(atlas,i,base,bases,depths,connected);
    g.restore();
    tile++;
  });
  const compile=atlas.material.onBeforeCompile;
  atlas.material.onBeforeCompile=shader=>{
    compile(shader);
    shader.vertexShader=shader.vertexShader.replace('#include <uv_vertex>',
      '#include <uv_vertex>\nvEmissiveMapUv=(vEmissiveMapUv+vec2(gl_InstanceID%8,gl_InstanceID/8))/vec2(8.,6.);');
  };
  atlas.material.customProgramCacheKey=()=>'fractal-rings';
  atlas.material.specularIntensity=.14;
  return {width:layout.width,params:layout.params,bases,scale:.59,live,atlas,rings,animate};
}

// Tour-only industrial design. The Rack module has two 1 BPM buttons.
export function tempoEncoder(width){
  const bases=[(BPM-20)/(300-20)],d=surface(44,44,6);
  ring(d,0,bases[0],bases,[0],[false]);
  const g=d.ctx;
  g.beginPath();g.arc(22,22,18,-2.55-Math.PI/2,(bases[0]-.5)*5.1-Math.PI/2);
  g.lineWidth=2.7;g.strokeStyle='#6491ff';g.shadowBlur=22;g.shadowColor='#6491ff';g.stroke();
  g.beginPath();g.arc(22+18*Math.sin((bases[0]-.5)*5.1),22-18*Math.cos((bases[0]-.5)*5.1),1.65,0,7);
  g.fillStyle='white';g.fill();
  return {width,bases,scale:.74,params:[[59,231]],rings:[d]};
}

// Session uses four beats per bar, four bars per phrase (link/src/panels.inc).
// Session subscribes to the same fractional beat as Drift, even when loaded late.
function sessionClock(d,x,y){
  const g=d.ctx;
  let previous=-1;
  return position=>{
    const beat=Math.floor(position);
    if(beat===previous)return;
    previous=beat;
    const phrase=Math.floor(beat/16)+1;
    const label=String(phrase).padStart(2,'0')+'.'+(Math.floor(beat/4)%4+1)+'.'+(beat%4+1);
    g.save();
    g.translate(-x,-y);
    g.fillStyle='#000';
    g.fillRect(108,69,92,25);
    g.fillRect(10,95,190,17);
    g.textAlign='right';g.textBaseline='middle';g.font='16px monospace';
    g.shadowColor='#4685ff';g.shadowBlur=7;g.fillStyle='#96c1ff';
    g.fillText(label,194,82,84);
    for(let i=0;i<16;i++){
      const on=i===beat%16;
      g.shadowBlur=on?9:0;
      g.fillStyle=on?'#c5edff':i%4===0?'#344d85':'#17233b';
      g.beginPath();
      g.roundRect(15+11*i+2*Math.floor(i/4),101,9,5,1);
      g.fill();
    }
    g.restore();
    d.texture.needsUpdate=true;
  };
}

// Preserve the Rack typography. Isolate luminous ink so bloom leaves black levels intact.
export function linkDisplays(unit,img,name,width,mm){
  let clock;
  const screens={
    Receive:[[117,11,49,21],[12,48,118,304]],
    Send:[[90,11,76,21],[52,48,119,304]],
    Session:[[131,11,64,21],[7,47,196,69],[62,281,28,17]]
  };
  for(const [x,y,w,h] of screens[name]){
    const d=surface(w,h,2),g=d.ctx;
    g.drawImage(img,x*2,y*2,w*2,h*2,0,0,w,h);
    if(name==='Session'&&y===47){
      // Remove the captured position and LEDs before baking the static glow.
      g.fillStyle='#000';
      g.fillRect(108-x,69-y,92,25);
      g.fillRect(10-x,95-y,190,17);
      clock=sessionClock(d,x,y);
    }
    const pixels=g.getImageData(0,0,w*2,h*2);
    const rgb=pixels.data;
    const rows=h===304;
    for(let i=0;i<rgb.length;i+=4){
      const blue=Math.max(0,rgb[i+2]-rgb[i]);
      const gray=Math.max(0,rgb[i]-22)*(rows?.84:1);
      rgb[i]=gray+blue*.20;
      rgb[i+1]=gray+blue*.52;
      rgb[i+2]=gray+blue*1.48;
    }
    g.putImageData(pixels,0,0);
    g.save();
    g.setTransform(1,0,0,1,0,0);
    g.globalCompositeOperation='lighter';
    for(const radius of [3,9]){
      g.filter='blur('+radius+'px)';
      g.globalAlpha=rows?.19:.45;
      g.drawImage(g.canvas,0,0);
    }
    g.restore();
    d.material.specularIntensity=rows?.045:.085;
    d.material.emissiveIntensity=rows?1.06:1.26;
    const geo=new T.PlaneGeometry(w*mm,h*mm);
    const uv=geo.attributes.uv;
    for(let i=0;i<uv.count;i++)uv.setY(i,1-uv.getY(i));
    const mesh=new T.Mesh(geo,d.material);
    mesh.position.set((x+w/2-width/2)*mm,(190-y-h/2)*mm,.055);
    unit.add(mesh);
  }

  return clock;
}
