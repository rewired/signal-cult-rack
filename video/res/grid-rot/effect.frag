// Adapted from Signal Cult Grid Rot, js/renderer.js
#version 130

in vec2 uv;out vec4 color;
uniform sampler2D image;uniform sampler2DArray history;uniform vec2 grid,size;
uniform float historyLayers,historyHead,historyCount,temporalRange,historyRate;uniform vec4 temporalModes;uniform float temporalSmear;
uniform vec4 regions[16];uniform vec2 traits[16];uniform float regionCount;
uniform float amount,shift,split,crush,overlay,fractureDepth,fractureAmount;
uniform float timeline,infectionAmount,infectionRadius,infectionSpeed,infectionDecay,infectionMutation,infectionDirection;
uniform float topologyType,topologyJitter,topologySkew,topologyWarp,topologyWarpSpeed;
uniform float targetUniform,targetBright,targetDark,targetEdges,targetMotion,targetBias;
uniform float opWeights[13],opStrengths[13],opTotal;uniform vec2 opSettings[13];
float noise(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
float luma(vec3 value){return dot(value,vec3(.2126,.7152,.0722));}
float edgeAt(vec2 p){vec2 d=vec2(1.5)/size;float x=luma(texture(image,p+vec2(d.x,0.)).rgb)-luma(texture(image,p-vec2(d.x,0.)).rgb),y=luma(texture(image,p+vec2(0.,d.y)).rgb)-luma(texture(image,p-vec2(0.,d.y)).rgb);return length(vec2(x,y));}
float motionAt(vec2 p,float layer){return abs(luma(texture(image,p).rgb)-luma(texture(history,vec3(p,layer)).rgb));}
vec2 topologyCell(vec2 p){vec2 base=floor(p);if(topologyType<1.5)return mod(base,grid);vec2 best=base;float bestDistance=1e9;for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){vec2 candidate=base+vec2(float(x),float(y));vec2 point=candidate+.5+(vec2(noise(candidate+13.),noise(candidate+71.))-.5)*topologyJitter;float distance=dot(p-point,p-point);if(distance<bestDistance){bestDistance=distance;best=candidate;}}return mod(best+grid,grid);}
int chooseOperator(vec2 p,float tick){if(opTotal<=0.)return -1;float pick=noise(p+tick*.013)*opTotal,used=0.;for(int i=0;i<13;i++){used+=opWeights[i];if(pick<used)return i;}return 12;}
void main(){
 vec4 fresh=texture(image,uv);vec2 mappedUv=uv;
 mappedUv.x+=(mappedUv.y-.5)*topologySkew;mappedUv+=vec2(sin((mappedUv.y+timeline*topologyWarpSpeed)*6.283),cos((mappedUv.x-timeline*topologyWarpSpeed)*6.283))*topologyWarp/grid;
 vec2 lattice=vec2(mappedUv.x,1.-mappedUv.y)*grid;
 if(topologyType<.5)lattice+=vec2((noise(vec2(floor(lattice.y),17.))-.5)*topologyJitter,(noise(vec2(floor(lattice.x),31.))-.5)*topologyJitter);vec2 cell=topologyCell(lattice);


 bool affected=false;float strength=0.;float tick=0.;
 for(int i=0;i<16;i++){
  if(float(i)>=regionCount)break;
  vec2 local=mod(cell-regions[i].xy+grid,grid);bool inside=local.x<regions[i].z&&local.y<regions[i].w;
  vec2 halfSize=regions[i].zw*.5,center=regions[i].xy+halfSize;
  vec2 outside=max(abs(mod(cell-center+grid*.5,grid)-grid*.5)-halfSize,0.);
  float distance=infectionDirection==1.?outside.x:infectionDirection==2.?outside.y:length(outside);
  if(infectionDirection==3.)distance=mod(local.y*grid.x+local.x,grid.x*grid.y);
  float cycle=infectionRadius+max(.001,infectionSpeed*infectionDecay);
  float phase=mod(timeline*infectionSpeed+traits[i].y*.001,cycle);
  float infected=infectionAmount*max(0.,1.-distance/max(.001,infectionRadius))*step(distance,min(infectionRadius,phase))*max(0.,1.-max(0.,phase-infectionRadius)/max(.001,infectionSpeed*infectionDecay));
  float candidate=inside?traits[i].x:traits[i].x*infected;if(candidate>strength){affected=candidate>0.;strength=candidate;tick=traits[i].y;}
 }
 float scale=1.;
 if(affected){for(int level=1;level<=3;level++){
  if(float(level)>fractureDepth)break;
  float seed=mod(floor(tick),997.);
  float n=mod(cell.x*73.+cell.y*151.+seed*199.+float(level)*37.,997.);
  float chance=mod(n*n+31.*n+17.,997.)/997.;
  if(chance>=fractureAmount)break;
  scale*=2.;
 }}
 vec2 fineGrid=grid*scale;
 cell=floor(lattice*scale);
 strength=min(1.,strength*(1.+infectionMutation));
 float lum=luma(texture(image,uv).rgb),previousLayer=mod(historyHead-1.+historyLayers,historyLayers);vec2 featureRadius=.28/grid;
 float edge=0.;if(targetBias>0. && targetEdges>0.) edge=max(edgeAt(uv),max(max(edgeAt(uv+vec2(featureRadius.x,0.)),edgeAt(uv-vec2(featureRadius.x,0.))),max(edgeAt(uv+vec2(0.,featureRadius.y)),edgeAt(uv-vec2(0.,featureRadius.y)))));edge=smoothstep(.015,.24,edge);
 float motion=0.;if(targetBias>0. && targetMotion>0. && historyCount>1.){motion=max(motionAt(uv,previousLayer),max(max(motionAt(uv+vec2(featureRadius.x,0.),previousLayer),motionAt(uv-vec2(featureRadius.x,0.),previousLayer)),max(motionAt(uv+vec2(0.,featureRadius.y),previousLayer),motionAt(uv-vec2(0.,featureRadius.y),previousLayer))));motion=smoothstep(.008,.16,motion);}
 float targetTotal=targetUniform+targetBright+targetDark+targetEdges+targetMotion;float targetScore=targetTotal>0.?(targetUniform+targetBright*lum+targetDark*(1.-lum)+targetEdges*edge+targetMotion*motion)/targetTotal:1.;
 strength*=mix(1.,clamp(targetScore,0.,1.),targetBias);affected=strength>0.;
 color=fresh;
 if(affected&&amount>0.){
  float n=noise(cell+floor(tick)*.137);int op=chooseOperator(cell,tick);float os=op<0?0.:opStrengths[op];
  vec2 d=vec2(n-.5,noise(cell+17.)-.5)*2.*shift/fineGrid,p=uv+d;
  vec2 origin=floor(uv*fineGrid)/fineGrid,local=fract(uv*fineGrid),mapped=local;
  if(op==0){float a=opSettings[0].y;mapped+=vec2(cos(a),sin(a))*opSettings[0].x*os;}
  else if(op==1){if(opSettings[1].x<.5||opSettings[1].x>1.5)mapped.x=1.-mapped.x;if(opSettings[1].x>.5)mapped.y=1.-mapped.y;}
  else if(op==2){int turns=int(mod(floor(opSettings[2].x),4.));for(int i=0;i<3;i++){if(i>=turns)break;mapped=vec2(1.-mapped.y,mapped.x);}}
  else if(op==3){mapped=(mapped-.5)/max(.1,mix(1.,opSettings[3].x,os))+.5;}
  else if(op==4){mapped+=vec2(floor(noise(cell+4.)*3.)-1.,floor(noise(cell+9.)*3.)-1.)*opSettings[4].x;}
  if(op==1||op==2||op==4)mapped=mix(local,mapped,os);
  if(op>=0&&op<=4)p=origin+mapped/fineGrid+d;
  vec3 damaged=texture(image,p).rgb;
  if(op>=8&&historyCount>1.){
   float frames=max(1.,opSettings[op].x),clock=floor(timeline*max(1.,historyRate)+.5),lag=1.,blend=0.;
   if(op==8){lag=mod(clock,max(1.,temporalRange));blend=temporalModes.x;}
   else if(op==9){lag=frames;blend=temporalModes.y;}
   else if(op==10){lag=mod(clock,frames);blend=temporalModes.z;}
   else if(op==11){lag=1.+2.*mod(clock,frames);blend=temporalModes.w;}
   else {lag=1.+noise(cell)*frames;blend=temporalSmear;}
   lag=min(lag,historyCount-1.);vec3 temporalSample=texture(history,vec3(p,mod(historyHead-lag+32.,32.))).rgb;
   if(op==12){float middle=min(max(1.,floor(frames*.5)),historyCount-1.),tail=min(frames,historyCount-1.);temporalSample=(temporalSample+texture(history,vec3(p,mod(historyHead-middle+32.,32.))).rgb+texture(history,vec3(p,mod(historyHead-tail+32.,32.))).rgb)/3.;}
   damaged=mix(damaged,temporalSample,clamp(blend*os,0.,1.));
  }
  if(op==5){
   int perm=int(opSettings[5].x);
   vec3 routed=perm==0?damaged.rgb:perm==1?damaged.gbr:perm==2?damaged.brg:perm==3?damaged.rbg:perm==4?damaged.grb:damaged.bgr;
   damaged=mix(damaged,routed,os);
  }if(op==6)damaged=mix(damaged,vec3(opSettings[6].x),os);if(op==7)damaged=mix(damaged,vec3(noise(cell+uv*opSettings[7].x)),os);
  vec2 rgb=vec2(split/fineGrid.x,0);if(split>0.&&op<0)damaged=vec3(texture(image,p+rgb).r,texture(image,p).g,texture(image,p-rgb).b);
  float levels=mix(256.,3.,crush);damaged=floor(damaged*(levels-1.)+.5)/(levels-1.);damaged*=1.-crush*n*.6;
  color=vec4(mix(fresh.rgb,damaged,amount*strength),fresh.a);
 }
 if(overlay>.5){vec2 f=fract(lattice*scale);vec2 px=fineGrid/size;float line=1.-step(px.x,f.x)*step(px.y,f.y);if(topologyType>.5&&topologyType<1.5)line=max(line,1.-step(max(px.x,px.y),abs(f.x-f.y)));color.rgb=mix(color.rgb,affected?vec3(.9,.5,1.):vec3(.35,.65,.55),line*.65);}
}