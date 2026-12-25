#version 130
// Adapted from SIGNAL CULT Raster Rupture. Copyright (c) 2026, Signal Cult and contributors.
// See LICENSE for the license notice.

in vec2 uv;out vec4 color;
uniform sampler2D sourceImage;
uniform sampler2D paperImage;
uniform int paperMode;
uniform sampler2D previousSource;
uniform sampler2D maskImage;
uniform sampler2D inkImage;
uniform bool inkImageEnabled;
uniform float threshold;
uniform float surfaceDamage;
uniform float fiberAmount;
uniform float microDetail;
uniform float detailRecovery;
uniform float directionAngle;
uniform float flowInfluence;
uniform float seed;
uniform vec3 inkColor;
uniform int style;
uniform int maskChannel;
uniform bool invertMask;
uniform bool maskEnabled;
uniform int combineMode;
uniform vec4 maskRoutes[9];
float hash(vec2 p){p+=vec2(seed*.1031,seed*.11369);vec3 p3=fract(vec3(p.xyx)*.1031);p3+=dot(p3,p3.yzx+33.33);return fract((p3.x+p3.y)*p3.z);}
float noise(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+1.),f.x),f.y);}
float fbm(vec2 p){float n=0.,a=.55;for(int i=0;i<5;i++){n+=noise(p)*a;p=vec2(p.x*2.03+17.1,p.y*1.91-8.4);a*=.48;}return n;}
float luma(vec3 c){return dot(c,vec3(.299,.587,.114));}
float userMask(vec2 p){if(!maskEnabled)return 1.;vec4 m=texture(maskImage,p);float v=maskChannel==1?m.r:maskChannel==2?m.g:maskChannel==3?m.b:maskChannel==4?m.a:luma(m.rgb);return invertMask?1.-v:v;}
float motionMask(vec2 p){return smoothstep(.025,.2,length(texture(sourceImage,p).rgb-texture(previousSource,p).rgb));}
vec4 sources(vec2 p){float a=userMask(p);float motion=mix(noise(p*vec2(4.,44.)),motionMask(p),flowInfluence);float bands=step(.7,noise(vec2(floor(p.y*96.),0.)));return vec4(a,1.-a,motion,bands);}
float routed(int index,vec2 p){float route=maskRoutes[index].x,target=route<0.?1.-userMask(p):userMask(p);return mix(1.,target,abs(route));}
void main(){
 vec2 texel=1./vec2(textureSize(sourceImage,0));
 vec2 imageSize=vec2(textureSize(sourceImage,0));float aspect=imageSize.x/imageSize.y,angle=radians(directionAngle+maskRoutes[6].y);
 vec2 screenDir=vec2(cos(angle),sin(angle)),screenNormal=vec2(-screenDir.y,screenDir.x);
 vec2 physical=(uv-.5)*vec2(aspect,1.);vec2 oriented=vec2(dot(physical,screenDir),dot(physical,screenNormal))+.5;
 // Cache raw clump and cut fields only. Keep the weighted paper sum
 // in the original shader expression to preserve rounding at thresholds.
 if(paperMode==1){
  color=vec4(fbm(oriented*vec2(13.,53.)),fbm(oriented*vec2(2.1,920.)),0.,1.);
  return;
 }
 vec3 src=texture(sourceImage,uv).rgb;float tone=luma(src);
 float edge=abs(luma(texture(sourceImage,uv+vec2(texel.x,0.)).rgb)-luma(texture(sourceImage,uv-vec2(texel.x,0.)).rgb))+abs(luma(texture(sourceImage,uv+vec2(0.,texel.y)).rgb)-luma(texture(sourceImage,uv-vec2(0.,texel.y)).rgb));
 float paper=fbm(oriented*vec2(7.,370.))*.55+fbm(oriented*vec2(43.,1450.))*.31;
 float clump=surfaceDamage==0.?0.:(paperMode==2?texelFetch(paperImage,ivec2(gl_FragCoord.xy),0).r:fbm(oriented*vec2(13.,53.)));float grit=hash(floor(gl_FragCoord.xy));
 float styleBias=style==1?.08:style==2?-.04:style==3?.13:0.;
 float soft=smoothstep(threshold+styleBias-.11,threshold+styleBias+.08,tone+edge*detailRecovery*.25);
 float toner=step(threshold+styleBias+(grit-.5)*microDetail*.42,tone+edge*detailRecovery*.3);
 float ink=mix(soft,toner,microDetail*.82);
 ink=mix(ink,pow(clamp(tone,0.,1.),.82),detailRecovery*.52);
 float pinholes=smoothstep(.63,.94,paper+(grit-.5)*.22)*surfaceDamage*fiberAmount;
 float dryClumps=smoothstep(.66,.9,clump)*surfaceDamage*.45;
 float horizontalCuts=surfaceDamage==0. || fiberAmount==0.?0.:smoothstep(.84,.99,(paperMode==2?texelFetch(paperImage,ivec2(gl_FragCoord.xy),0).g:fbm(oriented*vec2(2.1,920.))))*surfaceDamage*fiberAmount;
 float coverage=clamp(ink*(1.-pinholes*.82-horizontalCuts*.74)*(1.-dryClumps*.35),0.,1.);
 vec4 inkSample=inkImageEnabled?clamp(texture(inkImage,uv),0.,1.):vec4(0.);
 vec3 printed=mix(inkColor,inkSample.rgb,inkSample.a)*coverage*mix(.62,1.12,clamp(paper,0.,1.));if(style==3)printed*=vec3(1.,.93,.82);
 float surfaceMask=routed(6,uv)*surfaceDamage;
 color=vec4(mix(src,printed,.72+.28*surfaceMask),coverage);
}
