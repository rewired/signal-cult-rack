import {coverGlass,glassContacts} from './glass.js';
import * as T from 'three';
import {bases} from './oled.js';

export function sceneTools({finish=null,rack=false,extended=false,drift=false}={}){
  return {studio,assemble};
function studio(renderer,scene,hdr){
  hdr.mapping=T.EquirectangularReflectionMapping;
  const pm=new T.PMREMGenerator(renderer);
  scene.environment=pm.fromEquirectangular(hdr).texture;
  scene.environmentIntensity=.53;scene.environmentRotation.y=.36;
  pm.dispose();hdr.dispose();
  const key=new T.DirectionalLight(0xfff6eb,.65);
  key.position.set(-80,-75,175);scene.add(key);
  if(extended){
    key.target.position.x=-93;scene.add(key.target);
    key.position.multiplyScalar(1.7).add(key.target.position);
  }
  key.castShadow=true;
  Object.assign(key.shadow.camera,{left:extended?-440:rack?-242:drift?-150:-102,right:rack?242:drift?150:102,top:extended?255:rack?156:102,bottom:rack?-156:-102,near:10,far:extended?670:400});
  key.shadow.mapSize.set(rack?4096:2048,2048);key.shadow.bias=-.00015;key.shadow.normalBias=.09;
}
function assemble(scene,root,front,oled,drift,isVideo=false){
  front.flipY=false;front.colorSpace=T.SRGBColorSpace;front.anisotropy=8;
  if(!drift){
  // Update just the two mode-dependent legends.
  const legend=document.createElement('canvas');
  legend.width=92*6;legend.height=72*6;
  const label=legend.getContext('2d');
  const ink=oled.ink=new T.CanvasTexture(legend);
  ink.colorSpace=T.SRGBColorSpace;ink.flipY=false;ink.anisotropy=8;
  label.scale(6,6);label.textAlign='center';label.textBaseline='middle';
  let lastRoles;
  oled.legend=([,shape,detail])=>{
    const key=shape+'|'+detail;
    if(lastRoles===key)return;
    lastRoles=key;
    label.drawImage(front.image,264*6,249*6,92*6,72*6,0,0,92,72);
    [shape,detail].forEach((role,i)=>{
      if(!role)return;
      for(const row of [7,65]){
        const x=23+i*46;
        label.drawImage(front.image,262*6,(249+row-6)*6,6,72,x-22,row-6,44,12);
        label.fillStyle='#eeeeee';label.font=(row===7?'9':'8')+'px Arial';
        label.fillText(role.toUpperCase(),x,row,42);
      }
    });
    ink.needsUpdate=true;
  };
  oled.legend(oled.labels[Math.round(bases[0]*70)]);
  }
  // Project contact shadows in panel space.
  const ao=document.createElement('canvas');
  ao.width=isVideo?4*(oled.width||120):drift?3000:1800;ao.height=1520;
  const g=ao.getContext('2d');g.fillStyle='white';g.fillRect(0,0,ao.width,ao.height);
  root.updateMatrixWorld(true);
  root.traverse(o=>{
    if(!o.isMesh)return;
    const name=o.material.name;
    const r=name==='web_Satin nickel'?4:name==='web_OLED'?7.5*(oled.scale??(drift?.74:1)):name==='web_Brushed steel'?2.8:0;
    if(!r)return;
    const p=new T.Vector3().setFromMatrixPosition(o.matrixWorld);
    const x=(p.x+.21)*1800/152.4+ao.width/2,y=760-(p.y-.34)*1800/152.4;
    const grad=g.createRadialGradient(x,y,(r-.48)*11.81,x,y,(r+1.85)*11.81);
    grad.addColorStop(0,'#000e');grad.addColorStop(.38,'#0005');grad.addColorStop(1,'#0000');
    g.fillStyle=grad;g.fillRect(x-135,y-135,270,270);
  });
  const contacts=new T.CanvasTexture(ao);contacts.flipY=false;
  const styles={
    'Anodized graphite':[0xc4c5c6,.13,.86],'Machined edges':[0x74777b,.82,.39],
    'Satin nickel':[0xd5d4ce,.92,.28],'Graphite PVD':[0x414246,.75,.32],
    'Brushed steel':[0xb2b4bc,.9,.29],'Bushing':[0x18181a,.1,.4],
    'Socket cavity':[0x020202,.8,.99],'Black anodised aluminium':[0x28292b,.68,.34],
    'Diamond cut bevel':[0x858587,.89,.26],'Cap':[0x2d3034,.48,.44],'Recess':[0x080809,.65,.66]
  };
  const shared=new Map(),groups=new Map(),stripes=[];
  const fixedMarks=[],fixedRings=[];
  let ringGeometry;
  const geometry=new T.BoxGeometry(.5,2,.046);
  const marker=new T.MeshStandardMaterial({color:0xf8f8f6,roughness:.36,emissive:0x555555});
  root.traverse(o=>{
    if(!o.isMesh)return;
    const name=o.material.name.slice(4);
    const pos=new T.Vector3().setFromMatrixPosition(o.matrixWorld);
    const i=drift?o.userData.index:Math.round((pos.x+41.31733)/15.57867);
    if(name==='OLED'&&oled.atlas&&i!==oled.live){
      ringGeometry=o.geometry;
      fixedRings.push(o.matrixWorld);
      return;
    }
    if(name==='Smoked glass'){
      // The glass samples a subrectangle of the full Filter Cult panel.
      const geo=o.geometry;
      geo.computeBoundingBox();
      const size=geo.boundingBox.getSize(new T.Vector3());
      const bounds=new T.Box2(),uv=geo.attributes.uv;
      for(let j=0;j<uv.count;j++)bounds.expandByPoint(new T.Vector2().fromBufferAttribute(uv,j));
      const m=coverGlass(size.x,size.y,oled.screen.material,{
        uvRect:[bounds.min.x,bounds.min.y,bounds.max.x-bounds.min.x,bounds.max.y-bounds.min.y]
      });
      m.position.set(pos.x,pos.y,0);scene.add(m);return;
    }
    if(name==='OLED'){
      const m=new T.Mesh(o.geometry,oled.rings[i].material);
      m.applyMatrix4(o.matrixWorld);scene.add(m);return;
    }
    if(!shared.has(name)){
      const [color,metalness,roughness]=styles[name]||[0x333333,.2,.5];
      const m=new T.MeshStandardMaterial({color,metalness,roughness});
      if(name==='Anodized graphite'){
        m.map=front;m.bumpMap=front;m.bumpScale=.021;m.envMapIntensity=.42;m.aoMap=contacts;
        if(drift)m.onBeforeCompile=shader=>{
          shader.fragmentShader=shader.fragmentShader.replace('#include <map_fragment>',`
            #include <map_fragment>
            diffuseColor.rgb *= mix(.98,1.52,smoothstep(.03,.38,max(diffuseColor.r,diffuseColor.g)));
          `);
        };
        else m.onBeforeCompile=shader=>{
          shader.uniforms.legendMap={value:oled.ink};
          shader.fragmentShader='uniform sampler2D legendMap;\n'+shader.fragmentShader.replace('#include <map_fragment>',`
            vec2 pos=(vMapUv*vec2(450.,380.)-vec2(264.,249.))/vec2(92.,72.);
            vec4 panel=texture2D(map,vMapUv);
            vec4 legend=texture2D(legendMap,pos);
            diffuseColor *= all(lessThan(abs(pos-.5),vec2(.5))) ? legend : panel;
            diffuseColor.rgb *= mix(.98,1.5,smoothstep(.03,.38,max(diffuseColor.r,diffuseColor.g)));
          `).replace('#include <opaque_fragment>',
            'outgoingLight*=mix(.18,1.,texture2D(aoMap,vAoMapUv).r);\n#include <opaque_fragment>');
        };
        finish?.(m,isVideo?scene.name:drift?'Drift':'Filter',ao.width/4);
      }
      if(name==='Socket cavity'||name==='Recess')m.envMapIntensity=.03;
      if(name==='Graphite PVD'||name==='Satin nickel'||name==='Cap'){
        m.onBeforeCompile=shader=>{
          shader.vertexShader='varying vec3 vLocal;\n'+shader.vertexShader.replace('#include <begin_vertex>',
            '#include <begin_vertex>\nvLocal=position;');
          const gain=name==='Graphite PVD'?'mix(.045,1.,smoothstep(1.45,2.38,vLocal.z))':
            name==='Satin nickel'?'mix(.44,1.,smoothstep(.0,1.36,vLocal.z))':'1.';
          shader.fragmentShader='varying vec3 vLocal;\n'+shader.fragmentShader.replace('#include <opaque_fragment>',
            'outgoingLight*='+gain+';\n#include <opaque_fragment>');
        };
        m.customProgramCacheKey=()=>name;
      }
      shared.set(name,m);
    }
    if(!groups.has(o.geometry))groups.set(o.geometry,{mat:shared.get(name),matrices:[]});
    groups.get(o.geometry).matrices.push(o.matrixWorld);
    if(name==='Cap'){
      const k=oled.scale??(drift?.74:1);
      if(oled.scale){
        const angle=(oled.bases[i]-.5)*5.1;
        fixedMarks.push(new T.Matrix4().makeRotationZ(-angle).scale(new T.Vector3(k,k,k))
          .setPosition(pos.x+2.29*k*Math.sin(angle),pos.y+2.29*k*Math.cos(angle),4.67*k));
        return;
      }
      const stripe=new T.Mesh(geometry,marker);scene.add(stripe);
      stripes[i]=()=>{
        const angle=((drift?oled.bases:bases)[i]-.5)*5.1;
        stripe.rotation.z=-angle;

        stripe.scale.setScalar(k);
        stripe.position.set(pos.x+2.29*k*Math.sin(angle),pos.y+2.29*k*Math.cos(angle),4.67*k);
      };
      stripes[i]();
    }
  });
  for(const [geo,{mat,matrices}] of groups){
    const inst=new T.InstancedMesh(geo,mat,matrices.length);
    matrices.forEach((matrix,i)=>inst.setMatrixAt(i,matrix));
    inst.castShadow=true;inst.receiveShadow=true;scene.add(inst);
  }
  function instances(geo,mat,matrices){
    const mesh=new T.InstancedMesh(geo,mat,matrices.length);
    matrices.forEach((matrix,i)=>mesh.setMatrixAt(i,matrix));
    scene.add(mesh);
  }
  if(fixedMarks.length)instances(geometry,marker,fixedMarks);
  if(fixedRings.length)instances(ringGeometry,oled.atlas.material,fixedRings);
  glassContacts(scene,g);
  if(rack)return stripes;
  const shade=document.createElement('canvas');shade.width=768;shade.height=700;
  const ctx=shade.getContext('2d');ctx.filter='blur(24px)';ctx.fillRect(82,96,604,508);
  const shadow=new T.Mesh(new T.PlaneGeometry(isVideo?61:drift?310:194,177),new T.MeshBasicMaterial({
    transparent:true,map:new T.CanvasTexture(shade),opacity:.78,depthWrite:false}));
  shadow.position.set(3,-4,-6);scene.add(shadow);
  return stripes;
}
}
