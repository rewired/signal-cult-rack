// Rebuild the static viewer bundle when its sources change.
const fs = require('node:fs');
const path = require('node:path');
const {MeshoptEncoder: encoder} = require('meshoptimizer');
const out = path.resolve(__dirname, '../assets/3d');
require('esbuild').buildSync({
  entryPoints:[path.join(__dirname,'engine.js')],
  nodePaths:require.resolve.paths('three'),
  outfile:path.join(out,'engine.js'),bundle:true,minify:true,format:'esm',target:'es2020'
});

// Preserve named meshes, transforms and precision. This export uses one accessor per view.
async function pack() {
  await encoder.ready;
  const raw = fs.readFileSync(path.join(__dirname,'filtercult.glb'));
  const end = 20 + raw.readUInt32LE(12);
  const doc = JSON.parse(raw.subarray(20,end));
  const binary = raw.subarray(end+8);
  const ext = 'EXT_meshopt_compression';
  const chunks = [];
  let size = 0;
  for (const [i,view] of doc.bufferViews.entries()) {
    const [a,...rest] = doc.accessors.filter(a=>a.bufferView===i);
    if (!a || rest.length || a.byteOffset || view.byteStride) throw Error('Unsupported layout');
    const mode = view.target===34963?'INDICES':'ATTRIBUTES';
    const stride = view.byteLength/a.count;
    const bytes = binary.subarray(view.byteOffset,view.byteOffset+view.byteLength);
    const data = encoder.encodeGltfBuffer(bytes,a.count,stride,mode);
    view.buffer = 1;
    view.extensions = {[ext]:{buffer:0,byteOffset:size,byteLength:data.length,byteStride:stride,count:a.count,mode}};
    const pad = (4-data.length%4)%4;
    chunks.push(data,Buffer.alloc(pad));
    size += data.length+pad;
  }
  doc.buffers[0].extensions = {[ext]:{fallback:true}};
  doc.buffers.unshift({byteLength:size});
  for (const key of ['extensionsRequired','extensionsUsed']) (doc[key]??=[]).push(ext);
  const json = Buffer.from(JSON.stringify(doc));
  const padded = Buffer.concat([json,Buffer.alloc((4-json.length%4)%4,32)]);
  const header = Buffer.from(raw.subarray(0,20));
  header.writeUInt32LE(28+padded.length+size,8);
  header.writeUInt32LE(padded.length,12);
  const bin = Buffer.from(raw.subarray(end,end+8));
  bin.writeUInt32LE(size);
  fs.writeFileSync(path.join(out,'filtercult.glb'),Buffer.concat([header,padded,bin,...chunks]));
}
pack().catch(e=>{console.error(e);process.exitCode=1});

// The tour varies only cutoff. Sample Filter Cult's actual response at build time.
async function sample() {
  const noIO=()=>8;
  const {instance}=await WebAssembly.instantiate(fs.readFileSync(path.join(__dirname,'curve.wasm')),
    {wasi_snapshot_preview1:{fd_close:noIO,fd_seek:noIO,fd_write:noIO}});
  const mod=instance.exports;
  mod._initialize();
  const label=new Uint8Array(mod.memory.buffer,mod.label(7,0));
  const title=new TextDecoder().decode(label.subarray(0,label.indexOf(0)));
  const samples=new Int16Array(129*411);
  for(let i=0;i<=128;i++){
    const ptr=mod.curve(7,i/128,.55,.26,.5,.5,1);
    const trace=new Float32Array(mod.memory.buffer,ptr,411);
    for(let j=0;j<411;j++)samples[i*411+j]=Math.round(Math.max(-120,Math.min(60,trace[j]))*100);
  }
  fs.writeFileSync(path.join(out,'response.bin'),Buffer.concat([Buffer.from(samples.buffer),Buffer.from(title)]));
}
sample().catch(e=>{console.error(e);process.exitCode=1});
