import * as T from 'three';

function panelMap(w,seed,wipes){
  const c=document.createElement('canvas');
  c.width=w;c.height=380;
  const g=c.getContext('2d',{willReadFrequently:true});
  const rand=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296);
  function scan(image,size){
    g.setTransform(size/image.width,0,0,size/image.height,-rand()*size,-rand()*size);
    g.fillStyle=g.createPattern(image,'repeat');
    g.fillRect(0,0,4*image.width,4*image.height);
    return g.getImageData(0,0,w,380).data;
  }
  const data=scan(wipes,478);
  for(let y=0;y<380;y++){
    let grain=0;
    for(let x=0;x<w;x++){
      const i=4*(y*w+x);
      const nearEdge=Math.min(x,w-x,y,380-y)<17;
      data[i+1]=Math.max(0,data[i]-116)*1.8;
      data[i+2]=nearEdge?255:y>260?175:95;
      grain=.88*grain+(rand()-.5)*.32;
      data[i]=128+grain*101+(rand()-.5)*60;
      data[i+3]=255*rand();
    }
  }
  const map=new T.DataTexture(new Uint8Array(data.buffer),w,380);
  map.generateMipmaps=true;map.minFilter=T.LinearMipmapLinearFilter;map.magFilter=T.LinearFilter;
  map.anisotropy=4;map.needsUpdate=true;
  return map;
}

// Sample three procedural impressions, feathering the edges of each contact patch.
const contactShader=`
  varying vec2 vGlassUv;
  uniform sampler2D wipeMap;
  float contactOil(vec2 p,float angle,float width,float row){
    float c=cos(angle),s=sin(angle);
    vec2 q=mat2(c,-s,s,c)*p/vec2(width,width*.714);
    float fade=1.-smoothstep(.21,.49,length(q));
    vec2 uv=clamp(q,vec2(-.49),vec2(.49))+.5;
    uv.y=(uv.y+row)/3.;
    return fade*smoothstep(.435,.65,texture2D(finishTex,uv).r);
  }
`;

// Output strip bounds in panel coordinates. Send and Monitor have dark faces.
const strips={
  Drift:[642,177,97,170], Filter:[372.5,331.5,71.5,21.5],
  Fractal:[1134,313,111,22], Receive:[153,202,17,148], Session:[161,237,38,109]
};

export async function loadPatina(){
  if(new URLSearchParams(location.search).get('finish')==='clean')return null;
  const loader=new T.ImageLoader();
  const [prints,wipes,relief]=await Promise.all(['contact','wipes','relief'].map(
    name=>loader.loadAsync('assets/3d/'+name+'.webp')));
  // Linear data: tangent XY, steel roughness, inverse scratch mask.
  const steel=new T.Texture(relief);
  steel.flipY=false;steel.wrapS=steel.wrapT=T.RepeatWrapping;
  steel.anisotropy=4;steel.needsUpdate=true;
  const atlas=new T.Texture(prints);
  const glassWipes=new T.Texture(wipes);
  glassWipes.flipY=false;glassWipes.needsUpdate=true;
  atlas.flipY=false;atlas.anisotropy=4;atlas.needsUpdate=true;
  return function apply(m,name,w,glass=false){
    const strip=strips[name];
    const map=glass?atlas:panelMap(w,w*13+7,wipes);
    const original=m.onBeforeCompile;
    m.customProgramCacheKey=()=> 'patina-'+name+'-'+glass;
    m.onBeforeCompile=(shader,renderer)=>{
      original.call(m,shader,renderer);
      if(glass){
        shader.uniforms.wipeMap={value:glassWipes};
        // The monitor pulses its emissive texture. Keep residue in mesh coordinates.
        shader.vertexShader='varying vec2 vGlassUv;\n'+shader.vertexShader.replace(
          '#include <uv_vertex>', '#include <uv_vertex>\n vGlassUv=uv;');
      }else shader.uniforms.steelMap={value:steel};
      shader.uniforms.finishTex={value:map};
      shader.fragmentShader='uniform sampler2D finishTex;\n'+ (glass?contactShader:'uniform sampler2D steelMap;\n') +shader.fragmentShader
        .replace('#include <roughnessmap_fragment>',`
          #include <roughnessmap_fragment>

          ${glass?`
            vec2 p=vGlassUv*vec2(${w===310?'310.,304.':w===335?'335.,188.4375':'237.,304.'});
            float oil=(${w===310?
              'contactOil(p-vec2(49.,221.),.87,54.,1.)*.43+contactOil(p-vec2(260.,22.),-.74,48.,0.)*.29':
              w===335?'contactOil(p-vec2(303.,158.),-.83,48.,2.)*.32':
              'contactOil(p-vec2(209.,269.),1.12,51.,2.)*.37+contactOil(p-vec2(26.,39.),-.52,43.5,1.)*.24'});
            vec2 wipeUV=p/510.+${w===237?'vec2(.48,.35)':'vec2(.04,.08)'};
            float wipe=smoothstep(.48,.72,texture2D(wipeMap,wipeUV).r);
            roughnessFactor=clamp(roughnessFactor+oil*.72+wipe*.060,.0,1.);
          `:`
            vec4 detail=texture2D(finishTex,vMapUv);
            float oil=.45*detail.g;
            float wear=.60*detail.b;
            vec2 scratchUV=(2.0*vMapUv*vec2(${w}.,380.)+vec2(${w%173}.,${w%211}.))/492.;
            vec4 steel=texture2D(steelMap,scratchUV);
            float nick=(1.-steel.a)*wear;
            float roughDelta=(steel.b-80./255.)*2.2*wear;
            vec2 slope=(steel.rg-128./255.)*wear*1.35;
            vec2 grit=(detail.ar-.5);
            float coat=1.-smoothstep(.085,.35,max(diffuseColor.r,diffuseColor.g));
            // Read the live print before adding metal grain and wear.
            vec2 platePos=vMapUv*vec2(${w}.,380.);
            // Reverse the print mask on the light output strips.
            ${strip?`
            vec2 field=abs(platePos-vec2(${strip[0]},${strip[1]}))-vec2(${strip[2]},${strip[3]});
            float onLight=1.-smoothstep(3.,5.,length(max(field,vec2(0.))));
            ${name==='Drift'?'onLight*=smoothstep(9.,11.,length(platePos-vec2(740.,10.)));':''}
            `:'float onLight=0.;'}
            float bright=smoothstep(.04,.83,max(diffuseColor.r,max(diffuseColor.g,diffuseColor.b)));
            float inkHeight=mix(bright,1.-bright,onLight);
            // Keep the original graphite response under the local wear.
            roughnessFactor=clamp(roughnessFactor+coat*(.27*grit.y-.42*oil+roughDelta)-.07*nick,.18,1.);
            diffuseColor.rgb*=1.-.20*onLight*(1.-inkHeight);
            diffuseColor.rgb*=1.+coat*(grit.y*.36-.22*oil);
            diffuseColor.rgb+=vec3(.043,.045,.047)*nick*coat;
          `}
        `).replace('#include <normal_fragment_maps>',`
          ${glass?'':'vec3 panelNormal=normal;'}
          #include <normal_fragment_maps>
          ${glass?`
            // A thin film follows the same filtered contact mask as the roughness.
            vec3 dx=dFdx(-vViewPosition),dy=dFdy(-vViewPosition);
            vec3 tx=cross(dy,normal),ty=cross(normal,dx);
            float det=dot(dx,tx);
            vec3 filmGradient=(dFdx(oil)*tx+dFdy(oil)*ty)*sign(det)/max(abs(det),1e-8);
            normal=normalize(normal-.009*filmGradient);
          `:`
            // Use the live artwork for the print relief. Limit the slope at grazing angles.
            vec3 dx=dFdx(-vViewPosition),dy=dFdy(-vViewPosition);
            vec3 tx=cross(dy,panelNormal),ty=cross(panelNormal,dx);
            float det=dot(dx,tx);
            vec3 bevel=.152*(dFdx(inkHeight)*tx+dFdy(inkHeight)*ty)*sign(det)/max(abs(det),1e-8);
            vec3 inkNormal=normalize(panelNormal-bevel/max(1.,length(bevel)/.62));
            normal=inkNormal;
            normal=normalize(normal+mat3(viewMatrix)*vec3(grit*vec2(.075,.16)+slope,0.)*coat);
          `}
        `).replace('#include <opaque_fragment>',`
          ${glass?`
            float sheen=1.-clamp(dot(normal,normalize(vViewPosition)),0.,1.);
            outgoingLight+=vec3(.82,.92,1.)*oil*(.009+.064*sheen+.65*reflectedLight.indirectSpecular);
          `:`
            // About 10% darker in display values at the graphite's working brightness.
            outgoingLight*=1.-.18*coat*(1.-onLight)*(1.-inkHeight);
          `}
          #include <opaque_fragment>
        `);
    };
  };
}
