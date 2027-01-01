#pragma once
namespace video::analog {
inline constexpr char vertex[] = R"GLSL(#version 120
varying vec4 segment;
varying vec2 power;
void main(){
 gl_Position=gl_Vertex;
 segment=gl_MultiTexCoord0;
 power=gl_MultiTexCoord1.xy;
}
)GLSL";

inline constexpr char line[] = R"GLSL(#version 120
varying vec4 segment;
varying vec2 power;
uniform float width;
void main(){
 vec2 p=gl_FragCoord.xy-segment.xy, d=segment.zw-segment.xy;
 float t=clamp(dot(p,d)/max(dot(d,d),.0001),0.,1.);
 float a=1.-smoothstep(width-.65,width+.65,length(p-d*t));
 gl_FragColor=vec4(vec2(a*mix(power.x,power.y,t)),0.,1.);
}
)GLSL";

// Red stores slow phosphor energy, green the fast component. Preserve
// the intensity of a dim fresh sample independently of its age.
inline constexpr char history[] = R"GLSL(#version 120
uniform sampler2D previous,externalImage;
uniform vec2 size,fade,gain;
uniform float z;
uniform bool externalOn;
void main(){
 vec2 uv=gl_FragCoord.xy/size;
 vec2 old=max(vec2(0.),texture2D(previous,uv).rg*fade-vec2(.00001));
 float v=0.;
 if(externalOn){
  vec2 q=(uv-.5)/max(gain,vec2(.0001))+.5;
  if(all(greaterThanEqual(q,vec2(0.))) && all(lessThanEqual(q,vec2(1.)))){
   vec3 c=texture2D(externalImage,q).rgb;
   v=max(c.r,max(c.g,c.b))*z;
  }
 }
 gl_FragColor=vec4(max(old,vec2(v)),0.,1.);
}
)GLSL";

inline constexpr char display[] = R"GLSL(#version 120
uniform sampler2D store;
uniform vec2 size;
uniform vec3 beam,tail,ink;
uniform float bloom,brightness,grid;
uniform int scale,mode;
float stroke(float d){return 1.-smoothstep(.62,1.60,abs(d));}
vec2 repeatAt(vec2 p,float pitch){return abs(mod(p+pitch*.5,pitch)-pitch*.5);}
float marks(vec2 p,float u){
 float ticks=repeatAt(p,u*.2).x;
 return max(stroke(p.y),stroke(ticks)*step(p.y,u*(repeatAt(p,u).x<1.? .115:.052)));
}
// Seven-segment vector labels keep degree marks independent of fonts.
float digit(vec2 p,float n){
 float bits=n<.5?63.:n<1.5?6.:n<2.5?91.:n<3.5?79.:n<4.5?102.:
            n<5.5?109.:n<6.5?125.:n<7.5?7.:n<8.5?127.:111.;
 float id=abs(abs(p.y)-.5)<.31 && abs(p.x)>.25 ? (p.x>0.?(p.y>0.?1.:2.):(p.y>0.?5.:4.)) :
          (p.y>.5?0.:p.y<-.5?3.:6.);
 float d=id==0.||id==3.||id==6.?length(vec2(max(abs(p.x)-.48,0.),abs(p.y-floor(p.y+.5)))):
                                    length(vec2(abs(p.x)-.5,max(abs(abs(p.y)-.5)-.48,0.)));
 return mod(floor(bits/exp2(id)),2.)*(1.-smoothstep(.07,.22,d))*step(abs(p.y),1.16);
}
float polar(vec2 p,float u){
 float r=length(p);
 float angle=r<.001?0.:mod(atan(p.y,p.x)*57.29578+360.,360.);
 if(r>4.*u){
  if(u<43.)return 0.;
  float n=floor(angle/30.+.5)*30.;
  vec2 a=(p-4.28*u*vec2(cos(radians(n)),sin(radians(n))))/(u*.094);
  n=mod(n,360.);
  float count=n>=100.?3.:n>=10.?2.:1.;
  float x=a.x+.82*count;
  float k=floor(x/1.53);
  if(k>=0.&&k<count)return digit(vec2(mod(x,1.53)-.765,a.y),mod(floor(n/pow(10.,count-k-1.)),10.));
  return 1.-smoothstep(.07,.2,abs(length(vec2(x-1.53*count-.24,a.y-.85))-.19));
 }
 float rings=stroke(mod(r+.5*u,u)-.5*u);
 float rays=stroke(abs(mod(angle+15.,30.)-15.)*.01745329*r);
 float ticks=stroke(abs(mod(angle+1.,2.)-1.)*.01745329*r);
 float len=abs(mod(angle+15.,30.)-15.)<1.?.19:abs(mod(angle+5.,10.)-5.)<1.?.105:.05;
 return max(max(.53*rings,.41*rays),max(ticks*step((4.-len)*u,r),max(marks(abs(p),u),marks(abs(p.yx),u))));
}
float graticule(vec2 p){
 if(scale==0)return 0.;
 float u=min(size.x/(scale==4?9.:10.7),size.y/9.);
 if(scale==4)return polar(p,u);
 vec2 a=abs(p);
 if(a.x>5.*u+1.||a.y>4.*u+1.)return 0.;
 float axis=max(marks(a,u),marks(a.yx,u));
 vec2 d=repeatAt(a,u);
 if(scale==1)return max(axis,.43*stroke(min(d.x,d.y)));
 if(scale==2){
  float dotRadius=length(d)<.08*u? .038:.022;
  return max(axis,.69*(1.-smoothstep(-.5,.5,length(repeatAt(a,.5*u))-max(.8,u*dotRadius))));
 }
 vec2 b=abs(a-vec2(4.,3.)*u);
 return max(axis,.76*stroke(min(b.x,b.y))*step(max(b.x,b.y),.1*u));
}
void main(){
 vec2 st=gl_FragCoord.xy/size;
 vec3 g=vec3(0.);
 if(mode==0||mode==2)g=ink*grid*graticule(gl_FragCoord.xy-.5*size);
 if(mode==2){gl_FragColor=vec4(g,1.);return;}
 vec2 e=texture2D(store,st).rg;
 float v=e.x*brightness;
 if(mode==3){gl_FragColor=vec4(vec3(clamp(v,0.,1.)),1.);return;}
 vec2 halo=vec2(0.);
 if(bloom>0.)for(int i=0;i<8;i++){
  float t=float(i)*.78539816;
  vec2 d=vec2(cos(t),sin(t))/size;
  halo+=.11*texture2D(store,st+2.*d).rg+.05*texture2D(store,st+5.*d).rg+.02*texture2D(store,st+10.*d).rg;
 }
 vec2 light=(e+halo*bloom)*brightness;
 vec3 rgb=tail*max(0.,light.x-light.y)+beam*light.y;
 rgb+=vec3(.70)*pow(min(1.,e.y*brightness),4.);
 if(mode==0)rgb+=g+vec3(.006,.039,.037);
 gl_FragColor=vec4(min(rgb,vec3(1.)),1.);
}
)GLSL";
} // namespace video::analog
