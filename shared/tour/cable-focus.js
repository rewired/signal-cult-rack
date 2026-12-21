import * as T from 'three';

// Keep the plugs and cord out of the blur kernel. Retain the panels' depth
// so the metal tips stay hidden inside their sockets when compositing.
export function cableFocusPass(renderer,scene,camera,cable,panels){
  const size=new T.Vector2();
  const background=new T.WebGLRenderTarget(1,1,{
    generateMipmaps:true,minFilter:T.LinearMipmapLinearFilter,
    depthTexture:new T.DepthTexture(1,1),colorSpace:T.SRGBColorSpace
  });
  const foreground=background.clone();
  const uniforms={
    image:{value:background.texture},depth:{value:background.depthTexture},
    pull:{value:0},layer:{value:false},
    resolution:{value:size},lens:{value:new T.Vector4()}
  };
  const shader=new T.ShaderMaterial({
    uniforms,depthFunc:T.AlwaysDepth,
    vertexShader:`
      varying vec2 coord;
      void main(){coord=uv;gl_Position=vec4(position.xy,0.,1.);}
    `,
    fragmentShader:`
      varying vec2 coord;
      uniform sampler2D image,depth;
      uniform vec2 resolution;
      uniform float pull;
      uniform bool layer;
      uniform vec4 lens;
      void main(){
        float z=texture2D(depth,coord).x;
        // Let the blurred silhouette spill over its edge, while testing
        // actual plug geometry against the depth of the socket.
        gl_FragDepth=layer&&z==1. ? 0. : z;
        float near=lens.x,far=lens.y;
        float distanceToPanel=near*far/(far-z*(far-near));
        float separation=abs(distanceToPanel-lens.z);
        float coc=max(0.,separation-3.5)/distanceToPanel;
        float blur=lens.w*clamp(coc*4.,.23*(1.-pull),1.);
        if(layer)blur=lens.w*pull*.46;
        float lod=max(0.,log2(max(1.,blur*.55)));
        vec4 sum=textureLod(image,coord,lod);
        vec2 dir=vec2(1.,0.);
        for(int i=0;i<16;++i){
          float r=sqrt((float(i)+.5)/16.);
          sum+=textureLod(image,coord+dir*r*blur/resolution,lod);
          dir=mat2(-.73737,.67549,-.67549,-.73737)*dir;
        }
        sum/=17.;
        gl_FragColor=vec4(sum.rgb/max(sum.a,.0001),sum.a);
        #include <colorspace_fragment>
        gl_FragColor.rgb*=gl_FragColor.a;
      }
    `
  });
  const quad=new T.Mesh(new T.PlaneGeometry(2,2),shader);
  quad.frustumCulled=false;
  return (amount,focusDistance,pull)=>{
    renderer.getDrawingBufferSize(size);
    // Bound the offscreen workload independently of high-DPI canvas size.
    if(size.x*size.y>2304000)size.multiplyScalar(Math.sqrt(2304000/(size.x*size.y))).floor();
    background.setSize(size.x,size.y);
    uniforms.pull.value=pull;
    uniforms.lens.value.set(camera.near,camera.far,focusDistance,amount*Math.min(size.x,size.y)*.014);
    function drawLayer(target,front){
      uniforms.image.value=target.texture;
      uniforms.depth.value=target.depthTexture;
      uniforms.layer.value=front;
      shader.transparent=front;
      shader.premultipliedAlpha=true;
      shader.depthFunc=front?T.LessEqualDepth:T.AlwaysDepth;
      renderer.setRenderTarget(target);
      renderer.render(scene,camera);
      renderer.setRenderTarget(null);
      renderer.render(quad,camera);
    }
    cable.visible=false;
    drawLayer(background,false);
    cable.visible=true;
    for(const panel of panels)panel.visible=false;
    renderer.autoClear=false;
    if(pull>.001){
      // Blur the foreground separately so no green halo reaches the OLED.
      foreground.setSize(size.x,size.y);
      renderer.setRenderTarget(foreground);
      renderer.clear();
      drawLayer(foreground,true);
    }else renderer.render(scene,camera);
    renderer.autoClear=true;
    for(const panel of panels)panel.visible=true;
  };
}
