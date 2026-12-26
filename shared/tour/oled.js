import * as T from 'three';
export const bases=[7/80,.4,.55,.26,.5,.5,1,.5,.5];
export const depths=[0,.4,-.33,.56,0,0,0,0,0];
export const plugged=[false,true,true,true,false,false,false,false,false];
export const defaults=[7/80,.60,.22,0,.5,.5,1,.5,.5];
export const names=['Type','Cutoff','Resonance','Drive','A','B','Mix','C','D'];
export const clamp=v=>Math.min(1,Math.max(0,v));
const cyan='#20e6c1', hot='#6dffe6';
let wired=null;
export function patchInputs(source){
  if(!wired){bases[1]=.31;depths[1]=.62;}
  wired=source;
  for(let i=0;i<7;i++)plugged[i]=wired(i)!==null;
}
export function valuesAt(t){
  const v=[.42*Math.cos(t*.43),.7+.325*Math.sin(.82*t),.8-.45*Math.sin(.53*t),
    .7-.34*Math.sin(.67*t),.65*Math.cos(t),.67*Math.sin(t*.62+.4),-.64*Math.cos(t*.73),0,0];
  if(wired)for(let i=0;i<7;i++)v[i]=wired(i)*.1;
  return bases.map((b,i)=>{
    const value=clamp(b+(plugged[i]?depths[i]*v[i]:0));
    return i?value:Math.round(value*80)/80;
  });
}
async function probe(){
  const data=await (await fetch('assets/3d/response.bin')).arrayBuffer();
  const samples=new Int16Array(data,0,129*411),trace=new Float32Array(411);
  const title=new TextDecoder().decode(new Uint8Array(data,samples.byteLength));
  return {labels:{7:[title]},response(values){
    const x=values[1]*128,i=Math.min(127,Math.floor(x)),f=x-i;
    for(let j=0;j<411;j++){
      const k=i*411+j;
      trace[j]=(samples[k]*(1-f)+samples[k+411]*f)/100;
    }
    return trace;
  }};
}
const xy=(v,r=18)=>[22+r*Math.sin((v-.5)*5.1),22-r*Math.cos((v-.5)*5.1)];
export function surface(w,h,k,screen=true){
  const canvas=document.createElement('canvas');
  canvas.width=w*k;canvas.height=h*k;
  const ctx=canvas.getContext('2d',{alpha:false});
  ctx.scale(k,k);
  const texture=new T.CanvasTexture(canvas);
  texture.flipY=false;texture.colorSpace=T.SRGBColorSpace;
  texture.anisotropy=4;
  const display=w>44;
  const material=new T.MeshPhysicalMaterial({
    color:screen?0x080808:0x090c0e,roughness:display?.245:.29,metalness:0,
    specularIntensity:display?.34:.24,envMapIntensity:1.04,
    emissive:0xffffff,emissiveMap:texture,emissiveIntensity:1.03
  });
  if(screen)material.defines.SC_OLED_SCREEN=1;
  material.onBeforeCompile=shader=>{
    shader.uniforms.oledGrid={value:new T.Vector2(Number((w*1.38).toFixed(1)),Number((h*1.38).toFixed(1)))};
    shader.fragmentShader='uniform vec2 oledGrid;\n'+shader.fragmentShader.replace('#include <emissivemap_fragment>',`
      #include <emissivemap_fragment>
      vec2 px=vEmissiveMapUv*oledGrid;
      vec2 contrast=1.-smoothstep(vec2(.23),vec2(.51),fwidth(px));
      vec2 lattice=1.+contrast*.21*cos(px*6.283185);
      totalEmissiveRadiance*=lattice.x*lattice.y;
    `).replace('#include <opaque_fragment>',`
      #ifdef SC_OLED_SCREEN
        // Keep the unlit OLED at sRGB 8. Attenuate reflected studio light
        // separately so bright text keeps its original emission.
        vec3 reflection=max(outgoingLight-totalEmissiveRadiance,vec3(0.));
        float ink=max(totalEmissiveRadiance.r,max(totalEmissiveRadiance.g,totalEmissiveRadiance.b));
        outgoingLight=mix(diffuseColor.rgb,totalEmissiveRadiance,smoothstep(.004,.012,ink))
                      +reflection*.085;
      #endif
      #include <opaque_fragment>
    `);
  };

  return {ctx,texture,material,k};
}
export function ring(d,i,value,basesLocal=bases,depthsLocal=depths,connected=plugged,palette={}){
  const {accent=cyan,lit=hot,track="#284844",arcColor="#38e3c2"}=palette;
  const {ctx:g,k}=d,base=basesLocal[i],depth=depthsLocal[i];
  g.shadowBlur=0;g.fillStyle='#030506';g.fillRect(0,0,44,44);
  function circle(v,r,c){
    g.beginPath();g.arc(...xy(v),r,0,7);g.fillStyle=c;g.fill();
  }
  function arc(lo,hi,color){
    g.beginPath();g.arc(22,22,18,(lo-.5)*5.1-Math.PI/2,(hi-.5)*5.1-Math.PI/2);
    g.strokeStyle=color;g.lineWidth=3.3;g.stroke();
  }
  arc(0,1,connected[i]?track:'#323438');
  if(connected[i]){
    g.shadowColor=accent;
    if(depth)for(const radius of [8,4,2.1]){
      g.shadowBlur=k*radius;
      arc(Math.max(0,base-Math.abs(depth)),Math.min(1,base+Math.abs(depth)),arcColor);
    }
    g.shadowBlur=k*2;g.strokeStyle=lit;g.lineWidth=.6;g.beginPath();g.moveTo(20,40);g.lineTo(24,40);
    if(depth>=0){g.moveTo(22,38);g.lineTo(22,42)}
    g.stroke();
  }
  g.shadowBlur=0;circle(base,1.56,'#131617');
  g.shadowColor='#ffffffad';g.shadowBlur=k*1.35;circle(base,1.18,"#fff");
  if(connected[i]){
    g.shadowColor=accent;g.shadowBlur=k*3;circle(value,4.4,accent+'4a');
    g.shadowBlur=0;circle(value,2.65,palette.accent?'#090a0d':'#081d1c');circle(value,2.08,lit);
    if(Math.abs(value-base)<.034)circle(base,.84,'#fff');
  }
  d.texture.needsUpdate=true;
}
export async function displays(){
  const screen=surface(310,304,3);
  const rings=bases.map(()=>surface(44,44,7,false));
  const [img,{labels,response}]=await Promise.all([new T.ImageLoader().loadAsync('assets/3d/screen.webp?v=3'),probe()]);
  const g=screen.ctx;
  // Read the captured input trace once. The bars illustrate this fixed noise
  // spectrum attenuated by the sampled response, not a live audio stream.
  g.drawImage(img,0,0,310,304);
  const pixels=g.getImageData(30,660,870,192).data;
  const input=Array.from({length:290},(_,x)=>{
    for(let y=0;y<192;y++){
      const n=(y*870+3*x+1)*4;
      if(pixels[n+1]>85)return 64-y/3;
    }
    return 0;
  });
  const prev=[];
  function plot(t,edited=-1){
    const values=valuesAt(t),[,cut,res,drive,,,mix]=values;
    rings.forEach((r,i)=>{if(prev[i]!==values[i]||i===edited)ring(r,i,values[i])});
    if(prev.length&&values.every((v,i)=>prev[i]===v))return;
    prev.splice(0,prev.length,...values);
    const trace=response(values),hz=18*2**(cut*10);
    g.save();
    g.drawImage(img,0,0,310,304);
    g.fillStyle='#10100f';
    g.fillRect(301,0,9,12);
    g.fillRect(173,46,132,23);
    g.fillRect(110,194,195,22);
    g.fillRect(9,73,292,121);
    g.fillRect(9,219,292,66);
    g.textAlign='right';g.font='13px monospace';g.fillStyle=hot;
    g.fillText(hz>=1000?(hz/1000).toFixed(2)+' kHz':Math.round(hz)+' Hz',300,62);
    g.font='8px monospace';
    g.fillText('RES '+Math.round(res*100)+'%  DRV '+Math.round(drive*100)+'%  MIX '+Math.round(mix*100)+'%',300,208);
    const freqX=f=>10+290*Math.log10(f/20)/3;
    g.lineWidth=.45;g.strokeStyle='#383d3c';g.beginPath();
    for(const f of [20,50,100,200,500,1000,2000,5000,10000,20000]){
      const x=freqX(f);g.moveTo(x,74);g.lineTo(x,190);g.moveTo(x,220);g.lineTo(x,284);
    }
    for(let i=0;i<6;i++){g.moveTo(10,74+i*23.2);g.lineTo(300,74+i*23.2)}
    g.stroke();
    g.textAlign='left';g.font='6px monospace';g.fillStyle='#a5abaa';
    [12,0,-12,-24,-36].forEach((v,i)=>g.fillText(v,12,82+23.2*i));
    g.fillStyle='#10100f';g.fillRect(25,196,25,16);
    g.fillStyle=cyan;g.font='8px monospace';g.fillText('OUT',29,208);
    for(let x=0;x<290;x+=5){
      let h=0;
      for(let j=x;j<x+5;j++)h=Math.max(h,input[j]+trace[Math.round(j*410/290)]*64/78);
      g.fillRect(10+x,284,4,-Math.min(h,64));
    }
    g.beginPath();input.forEach((v,x)=>g.lineTo(10+x,284-v));
    g.strokeStyle='#b8b8b8';g.lineWidth=.9;g.stroke();
    g.beginPath();g.arc(Math.max(10,freqX(hz)),190,2.4,0,7);g.fill();
    g.beginPath();
    for(let x=0;x<=410;x++)g.lineTo(10+x*290/410,190-clamp((trace[x]+48)/60)*116);
    g.shadowColor=cyan;g.shadowBlur=6;g.strokeStyle=hot;g.lineWidth=1.5;g.stroke();
    g.restore();screen.texture.needsUpdate=true;
  }
  const output={screen,rings,plot,labels};plot(0);return output;
}


// Upload changing canvases as raw RGBA to avoid synchronous browser sRGB
// conversion. Write the same pixels into an sRGB target before mip filtering.
export function displayUploads(renderer,displays){
  const camera=new T.Camera();
  const copy=new T.ShaderMaterial({
    uniforms:{source:{value:null}},depthTest:false,depthWrite:false,
    vertexShader:'void main(){gl_Position=vec4(position.xy,0.,1.);}',
    fragmentShader:`
      uniform sampler2D source;
      void main(){
        gl_FragColor=sRGBTransferEOTF(texelFetch(source,ivec2(gl_FragCoord.xy),0));
      }`
  });
  const quad=new T.Mesh(new T.PlaneGeometry(2,2),copy);
  quad.frustumCulled=false;
  const surfaces=displays.map(({texture,material})=>{
    const {width,height}=texture.image;
    const target=new T.WebGLRenderTarget(width,height,{
      colorSpace:T.SRGBColorSpace,depthBuffer:false,generateMipmaps:true,
      minFilter:texture.minFilter,anisotropy:texture.anisotropy
    });
    texture.colorSpace=T.NoColorSpace;
    texture.generateMipmaps=false;
    texture.minFilter=T.NearestFilter;
    material.emissiveMap=target.texture;
    return {texture,target,version:-1};
  });
  return ()=>{
    for(const entry of surfaces){
      const {texture,target}=entry;
      if(entry.version===texture.version)continue;
      entry.version=texture.version;
      copy.uniforms.source.value=texture;
      renderer.setRenderTarget(target);
      renderer.render(quad,camera);
      renderer.setRenderTarget(null);
    }
  };
}
