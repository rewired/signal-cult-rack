#version 130
// Adapted from SIGNAL CULT Raster Rupture. Copyright (c) 2026, rewired-vfx and contributors.
// See LICENSE for the license notice.
in vec2 uv;out vec4 color;
uniform sampler2D rendered;uniform sampler2D sourceImage;uniform sampler2D maskImage;
uniform float amount;uniform int viewMode;uniform int maskChannel;uniform bool invertMask;uniform bool maskEnabled;
float luma(vec3 c){return dot(c,vec3(.299,.587,.114));}
void main(){
 if(viewMode==2){color=texture(sourceImage,uv);return;}
 if(viewMode==1){
  vec4 m=texture(maskImage,uv);
  float mask=maskEnabled?(maskChannel==1?m.r:maskChannel==2?m.g:maskChannel==3?m.b:maskChannel==4?m.a:luma(m.rgb)):1.;
  if(maskEnabled&&invertMask)mask=1.-mask;
  color=vec4(vec3(mask),1);
  return;
 }
 vec4 source=texture(sourceImage,uv);
 color=vec4(mix(source.rgb,texture(rendered,uv).rgb,amount),source.a);
}
