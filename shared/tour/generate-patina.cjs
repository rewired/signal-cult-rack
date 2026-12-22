// Rebuild the three material maps from scratch with Node and ImageMagick 7.
// Input consists only of numeric seeds and the parameters below.
const {execFileSync}=require('node:child_process');
const path=require('node:path');
const out=path.resolve(__dirname,'../assets/3d');
const tau=Math.PI*2;
const clamp=t=>Math.max(0,Math.min(1,t));
const byte=x=>Math.round(clamp(x/255)*255);
const mix=(a,b,t)=>a+(b-a)*t;
const ease=x=>x*x*(3-2*x);
function rng(seed){
  return ()=>((seed=(Math.imul(seed,1664525)+1013904223)>>>0)/4294967296);
}
function noise(random,period=256){
  const grid=Float32Array.from({length:period**2},()=>2*random()-1);
  const wrap=i=>(i%period+period)%period;
  return (x,y)=>{
    const i=Math.floor(x),j=Math.floor(y),u=ease(x-i),v=ease(y-j);
    const a=wrap(i),b=wrap(i+1),c=wrap(j)*period,d=wrap(j+1)*period;
    return mix(mix(grid[c+a],grid[c+b],u),mix(grid[d+a],grid[d+b],u),v);
  };
}
function save(name,w,h,pixels){
  const rgba=pixels.length===w*h*4;
  execFileSync('magick',['-size',w+'x'+h,'-depth','8',rgba?'rgba:-':'gray:-',
    '-define','webp:lossless=true',path.join(out,name+'.webp')],{input:pixels});
}

// Three partial impressions. Distort an asymmetric loop around an off-centre
// core. Local slip, gaps in pressure and dry ridges break up the pattern.
function contacts(){
  const random=rng(69218),buf=Buffer.alloc(112*240);
  for(const [row,angle,core,bend] of [[0,-.28,-43,.16],[1,-.34,54,-.23],[2,-.77,49,.29]]){
    const n=noise(random),c=Math.cos(angle),s=Math.sin(angle);
    for(let j=0;j<80;j++)for(let i=0;i<112;i++){
      const x=i-56,y=j-40;
      const u=x*c+y*s+3.4*n(i/17,j/23)+.55*n(i/4,j/5);
      const v=y*c-x*s+3*n(i/21+51,j/14)+.008*u*u*bend;
      const t=u-core;
      const r=Math.hypot(.78*t,v+bend*t+.006*t*t)+.18*t;
      const phase=r/3.35+.17*n(u/9,v/8)+.055*n(u/2,v/2);
      const ridge=Math.cos(tau*phase);
      const pressure=clamp(.76-.00018*u*u-.00038*v*v+.85*n(u/14,v/12)+.49*n(u/4,v/5));
      const residue=pressure*(13*ridge+15)+18*n(i/11,j/10)+12*n(i/3,j/3);
      buf[(row*80+j)*112+i]=byte(121+residue+31*(random()+random()-1));
    }
  }
  save('contact',112,240,buf);
}

// A soft film swept by curved, overlapping bundles of fine fibres.
function wipes(){
  const random=rng(84932),n=noise(random),buf=Buffer.alloc(256*256);
  const strokes=Array.from({length:520},()=>{
    const angle=random()*tau;
    return {x:random()*256,y:random()*256,c:Math.cos(angle),s:Math.sin(angle),
      w:4+random()*9,h:8+random()*17,b:(random()-.5)*.043,k:random()*200,a:random()*2-1};
  });
  for(let y=0;y<256;y++)for(let x=0;x<256;x++){
    let film=0;
    for(const t of strokes){
      const dx=((x-t.x+384)%256)-128,dy=((y-t.y+384)%256)-128;
      const u=dx*t.c+dy*t.s,v=dy*t.c-dx*t.s+t.b*u*u;
      const e=1-(u/t.h)**2-(v/t.w)**2;
      if(e>0)film=mix(film,15*t.a+15*n(v*.57,t.k+u/28)+10*n(v/4,u/13+t.k),ease(e));
    }
    buf[y*256+x]=byte(127+.89*film+9*n(x/4,y/4)+8*n(x/2,y/2)+11*(random()-.5));
  }
  save('wipes',256,256,buf);
}

// Curved tool tracks and groups of fine abrasions wrap across tile boundaries.
// RG stores the tangent slopes, B roughness and A the inverse wear mask.
function steel(){
  const random=rng(19539),size=512,buf=Buffer.alloc(size*size*4);
  const groove=new Float32Array(size*size),n=noise(random,128),fine=noise(random,256);
  const index=(x,y)=>(y&511)*512+(x&511);
  for(let l=0;l<446;l++){
    const angle=tau*random(),c=Math.cos(angle),s=Math.sin(angle);
    const cx=random()*size,cy=random()*size,length=2+random()**3*71;
    const curve=(random()-.5)*.36,count=random()<.14?4:1;
    for(let k=0;k<count;k++){
      const offset=k*(1+3*random()),width=.27+random()**3*.49;
      const strength=(8+random()**2*75)/(1+.5*k);
      for(let j=0;j<=length*3;j++){
        const t=j/(length*3),u=t*length,v=offset+curve*u*(1-t)+.18*n(u/2,l);
        const x=cx+c*u-s*v,y=cy+s*u+c*v;
        const h=strength*Math.sin(Math.PI*t)**.45*clamp(.69+.72*n(u/4,l+k)+.47*(random()-.5));
        for(let a=Math.floor(x)-1;a<=x+2;a++)for(let b=Math.floor(y)-1;b<=y+2;b++){
          const idx=index(a,b);
          groove[idx]=Math.max(groove[idx],h*Math.exp(-((x-a)**2+(y-b)**2)/(2*width**2)));
        }
      }
    }
  }
  for(let y=0;y<size;y++)for(let x=0;x<size;x++){
    const i=index(x,y),g=groove[i];
    const dx=groove[index(x+1,y)]-groove[index(x-1,y)];
    const dy=groove[index(x,y-1)]-groove[index(x,y+1)];
    const grit=()=>fine(x/2+random()*.2,y/2+random()*.2);
    const quant=(a,q)=>byte(Math.round(a/q)*q);
    buf[4*i]=quant(122+1.45*dx+15*grit()+18*(random()-.5),8);
    buf[4*i+1]=quant(124+1.45*dy+12*fine(x/2+84,y/2)+14*(random()-.5),8);
    buf[4*i+2]=quant(80+8*n(x/4,y/4)+6*grit()+g*(.02+1.45*n(x/8,y/8)),5);
    buf[4*i+3]=255-quant(2*g,2);
  }
  save('relief',size,size,buf);
}
contacts();
wipes();
steel();
