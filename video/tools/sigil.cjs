// Run with NODE_PATH pointing at tools/three-viewer/node_modules (three 0.180.0).
const fs = require('node:fs');
const path = require('node:path');
const THREE = require('three');

// Only the absolute commands used in the kit artwork are supported.
function contours(d) {
  const tokens = d.match(/[a-z]|-?\d+(?:\.\d+)?/ig);
  const x = () => (+tokens.shift()-35)/54;
  const y = () => (54-tokens.shift())/54;
  const paths = [];
  let p;
  while (tokens.length) {
    switch (tokens.shift()) {
      case 'M': paths.push(p = new THREE.Shape()); p.moveTo(x(),y()); break;
      case 'V': p.lineTo(p.currentPoint.x,y()); break;
      case 'C': p.bezierCurveTo(x(),y(),x(),y(),x(),y()); break;
      case 'Z': p.closePath(); break;
      default: throw Error('Unexpected artwork command');
    }
  }
  return paths;
}

// Weight each adjacent face by its corner angle. Counting triangles instead
// would bias the two ends of each extruded quad in opposite directions.
function smooth(mesh) {
  const {position,normal} = mesh.attributes;
  const groups = new Map(), corners = [];
  const read = (a,i)=>new THREE.Vector3().fromBufferAttribute(a,i);
  for (let i=0;i<position.count;i++) {
    const v=read(position,i), n=read(normal,i);
    const k=v.toArray().map(x=>Math.round(x*1e6)).join(',');
    const group=groups.get(k) || [];
    groups.set(k,group);
    const edge=j=>read(position,i-i%3+(i+j)%3).sub(v);
    group.push({n,weight:edge(1).angleTo(edge(2))});
    corners.push(group);
  }
  corners.forEach((group,i)=>{
    const sum=new THREE.Vector3(), face=read(normal,i);
    for (const {n,weight} of group)
      if (n.dot(face)>.8) sum.addScaledVector(n,weight);
    sum.normalize();
    normal.setXYZ(i,sum.x,sum.y,sum.z);
  });
  return mesh.attributes;
}

function generate() {
  const svg = fs.readFileSync(path.join(__dirname,'../../shared/kit/assets/brand/signal-cult-dark.svg'),'utf8');
  const data = [], parts = [];
  for (const [,fill,d] of svg.matchAll(/<path fill="(#[\da-f]+)" d="([^"]+)"/ig)) {
    const shapes = contours(d);
    const color = new THREE.Color(fill).toArray();
    if (shapes.length === 4) {
      shapes[1].holes.push(shapes.pop());
      parts.push({name:'Signal',shapes,color});
    } else if (shapes.length === 2) {
      parts.push({name:'Ring L',shapes:[shapes[0]],color},{name:'Ring R',shapes:[shapes[1]],color});
    }
  }
  if (parts.map(p=>p.name).join('/')!=='Ring L/Ring R/Signal') throw Error('Unexpected artwork layout');
  const accessors=[];
  for (const {shapes,color} of parts) {
    const bounds=new THREE.Box3(), start=data.length;
    const radius = 0.68/54;
    const mesh = new THREE.ExtrudeGeometry(shapes, {
      curveSegments: 36, depth: .18, bevelThickness: radius, bevelSize: radius,
      bevelOffset: -radius, bevelSegments: 6
    }).translate(0,0,-.09);
    const {position,normal} = smooth(mesh);
    // Keep the bevel tangent to the planar caps. Triangle fans must not
    // interpolate the bevel's normals across the entire face.
    const cap = .09 + radius;
    for (let i=0;i<position.count;i++) {
      const v = new THREE.Vector3().fromBufferAttribute(position,i);
      bounds.expandByPoint(v);
      const n = new THREE.Vector3().fromBufferAttribute(normal,i);
      if (Math.abs(v.z) > cap-1e-6) n.set(0,0,Math.sign(v.z));
      data.push(...v.toArray(),...n.toArray(),...color);
    }
    for (const offset of [0,12,24]) {
      accessors.push({bufferView:0,byteOffset:start*4+offset,componentType:5126,
        count:(data.length-start)/9,type:'VEC3',
        ...(offset===0?{min:bounds.min.toArray(),max:bounds.max.toArray()}:{})});
    }
  }
  const bin = Buffer.from(new Float32Array(data).buffer);
  const doc = {
    asset:{version:'2.0',generator:'Signal Cult Sigil 2'}, scene:0, scenes:[{nodes:[0,1,2]}],
    nodes:parts.map(({name},mesh)=>({name,mesh})),
    meshes:parts.map(({name},i)=>({name,primitives:[{
      attributes:{POSITION:3*i,NORMAL:3*i+1,COLOR_0:3*i+2},material:0}]})),
    materials:[{pbrMetallicRoughness:{metallicFactor:.32,roughnessFactor:.24}}],
    buffers:[{byteLength:bin.length}],
    bufferViews:[{buffer:0,byteLength:bin.length,byteStride:36,target:34962}],
    accessors
  };
  const json = JSON.stringify(doc);
  const meta = Buffer.from(json.padEnd(Math.ceil(json.length/4)*4));
  const words = (...w)=>Buffer.from(new Uint32Array(w).buffer);
  const out = path.join(__dirname,'../res/mesh');
  fs.mkdirSync(out,{recursive:true});
  fs.writeFileSync(path.join(out,'sigil.glb'),Buffer.concat([
    words(0x46546c67,2,28+meta.length+bin.length,meta.length,0x4e4f534a),meta,
    words(bin.length,0x004e4942),bin]));
  parts.forEach(({name},i)=>console.log(name,accessors[3*i].count/3,'triangles'));
}
generate();
