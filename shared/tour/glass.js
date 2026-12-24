import * as T from 'three';

// Millimetres relative to the front of the metal panel. The separate rim
// reflects the studio without stretching the last row of luminous pixels.
const height=.50, bevel=.20;
const edge=new T.MeshStandardMaterial({color:0x101316,roughness:.19,metalness:0,envMapIntensity:.62});

export function coverGlass(width,depth,material,{flip=true,uvRect=[0,0,1,1]}={}){
  const [u,v,du,dv]=uvRect;
  const radius=Math.min(.74,depth*.065,width*.065);
  const x=width/2-radius,y=depth/2-radius;
  const points=[],uv=[],indices=[];
  const segments=5,count=4*(segments+1);
  // Duplicated seams give the polished face, chamfer and wall distinct normals.
  function loop(inset,z){
    for(let corner=0;corner<4;corner++){
      for(let j=0;j<=segments;j++){
        const a=(corner+j/segments)*Math.PI/2;
        const px=(corner===0||corner===3?x:-x)+(radius-inset)*Math.cos(a);
        const py=(corner<2?y:-y)+(radius-inset)*Math.sin(a);
        points.push(px,py,z);
        uv.push(u+du*(.5+px/width),v+dv*(.5+(flip?-py:py)/depth));
      }
    }
  }
  loop(bevel,height);
  for(let i=1;i<count-1;i++)indices.push(0,i,i+1);
  const faceCount=indices.length;
  function band(inset,z,outer,bottom){
    const base=points.length/3;
    loop(inset,z);loop(outer,bottom);
    for(let i=0;i<count;i++){
      const a=base+i,b=base+(i+1)%count;
      indices.push(a,a+count,b,b,a+count,b+count);
    }
  }
  band(bevel,height,0,height-bevel);
  band(0,height-bevel,0,-.04);
  const geo=new T.BufferGeometry();
  geo.setAttribute('position',new T.Float32BufferAttribute(points,3));
  geo.setAttribute('uv',new T.Float32BufferAttribute(uv,2));
  geo.setIndex(indices);geo.computeVertexNormals();
  geo.addGroup(0,faceCount,0);
  geo.addGroup(faceCount,indices.length-faceCount,1);
  const mesh=new T.Mesh(geo,[material,edge]);
  mesh.userData.glassFootprint={width,depth,radius};
  return mesh;
}

// Bake a narrow, symmetric falloff into the panel's existing contact map.
export function glassContacts(panel,ctx){
  const scale=ctx.canvas.height/(380*5.08/15);
  ctx.save();
  ctx.translate(ctx.canvas.width/2,ctx.canvas.height/2);
  ctx.scale(scale,-scale);
  for(const mesh of panel.children){
    const footprint=mesh.userData.glassFootprint;
    if(!footprint)continue;
    const {width,depth,radius}=footprint;
    const {x,y}=mesh.position;
    ctx.beginPath();
    ctx.roundRect(x-width/2,y-depth/2,width,depth,radius);
    ctx.strokeStyle='rgba(0,0,0,0.028)';
    for(let i=1;i<=10;i++){
      ctx.lineWidth=1.6*(1-Math.sqrt(1-i/10));
      ctx.stroke();
    }
  }
  ctx.restore();
}
