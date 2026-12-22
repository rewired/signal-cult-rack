// Standalone visual check using the same GLB and shaders as Rack.
const fs=require('node:fs'), path=require('node:path');
const src=fs.readFileSync(path.join(__dirname,'../src/mesh.hpp'),'utf8');
const [vert,frag]=[...src.matchAll(/R"GLSL\(#version 130([\s\S]*?)\)GLSL"/g)].map(m=>m[1]);
const model=fs.readFileSync(path.join(__dirname,'../res/mesh/sigil.glb'));
const bin=model.subarray(28+model.readUInt32LE(12));
const doc=JSON.parse(model.subarray(20,20+model.readUInt32LE(12)).toString());
const ranges=doc.meshes.map(m=>doc.accessors[m.primitives[0].attributes.POSITION]);
const shaders=[
  'in vec4 position; in vec3 normal, pigment;\n'+vert.replaceAll('gl_Vertex','position').replaceAll('gl_Normal','normal').replaceAll('gl_Color','pigment'),
  'out vec4 result;\n'+frag.replaceAll('gl_FragColor','result')
];
fs.writeFileSync(process.argv[2],`<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width, initial-scale=1">
<title>Mesh · Signal Cult</title>
<style>
*{box-sizing:border-box}body{margin:0;color:#f4f3ef;background:#09090b;font:14px system-ui}
main{height:100dvh;display:grid;grid-template-rows:auto 1fr auto;padding:3vh 5vw}
header,footer,label{display:flex;align-items:center;gap:18px}header{justify-content:space-between}
strong{font-size:20px;letter-spacing:1px}b{color:#e5334b}canvas{width:100%;height:100%;min-height:0;cursor:grab;touch-action:none}
footer{justify-content:center;flex-wrap:wrap}button{background:#242429;border:1px solid #444;color:inherit;padding:9px 18px;border-radius:20px;cursor:pointer}
input{accent-color:#e5334b;width:min(24vw,180px)}a{color:inherit;text-decoration:none}
</style><main><header><strong><a href="https://rewired.github.io/signal-cult-rack/">SIGNAL CULT</a> <b>/</b> MESH</strong><span>Drag to rotate</span></header>
<canvas id="view"></canvas><footer>
<input hidden id="clip" type="file" accept="video/*"><button id="choose">Load video</button>
<button id="unplug" hidden>Remove video</button>
<label>Object <select id="part"><option>All</option><option>Ring L</option><option>Ring R</option><option>Signal</option></select></label>
<label>Z <input id="roll" type=range min=-180 max=180 value=0></label>
<button id="spin">Rotate</button><button id="split">Separate</button><label>Light <input id="lamp" type=range min=-180 max=180 value=-35></label>
<label>Reflection <input id="shine" type=range min=0 max=200 value=85></label><button id="reset">Reset</button></footer></main>
<script>
const canvas=document.querySelector('canvas'), gl=canvas.getContext('webgl2',{antialias:true});
const p=gl.createProgram();
${JSON.stringify(shaders)}.forEach((s,i)=>{
 const sh=gl.createShader(i?gl.FRAGMENT_SHADER:gl.VERTEX_SHADER);
 gl.shaderSource(sh,'#version 300 es\\nprecision highp float;\\n'+s);gl.compileShader(sh);
 if(!gl.getShaderParameter(sh,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(sh));
 gl.attachShader(p,sh);
});
gl.linkProgram(p);if(!gl.getProgramParameter(p,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(p));
gl.useProgram(p);
const data=Uint8Array.from(atob('${bin.toString('base64')}'),x=>x.charCodeAt(0));
gl.bindBuffer(gl.ARRAY_BUFFER,gl.createBuffer());gl.bufferData(gl.ARRAY_BUFFER,data,gl.STATIC_DRAW);
['position','normal','pigment'].forEach((key,i)=>{
 const a=gl.getAttribLocation(p,key);gl.enableVertexAttribArray(a);gl.vertexAttribPointer(a,3,gl.FLOAT,false,36,i*12);
});
gl.enable(gl.DEPTH_TEST);
gl.bindTexture(gl.TEXTURE_2D,gl.createTexture());
gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);
for(const side of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D,side,gl.CLAMP_TO_EDGE);
gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,1,1,0,gl.RGBA,gl.UNSIGNED_BYTE,new Uint8Array(4));
gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL,true);
const video=document.createElement('video');
video.loop=video.muted=video.playsInline=true;
let url=null;
choose.onclick=()=>clip.click();
function removeVideo(){
 video.pause();video.removeAttribute('src');video.load();
 if(url)URL.revokeObjectURL(url);
 url=null;unplug.hidden=true;draw();
}
unplug.onclick=removeVideo;
clip.onchange=async()=>{
 const file=clip.files[0];if(!file)return;
 clip.value='';removeVideo();
 const current=url=URL.createObjectURL(file);
 video.src=current;unplug.hidden=false;
 try{await video.play()}catch(e){if(url===current){removeVideo();alert('Cannot play this video in this browser.')}}
};
const initial=()=>[[12,-28,0],[0,0,0],[0,0,0],[0,0,0]];
let pose=initial(),play=false,prev=0;
const selected=()=>pose[part.selectedIndex];
part.onchange=()=>{toggle(false);roll.value=selected()[2]};
roll.oninput=()=>{selected()[2]=Number(roll.value);draw()};
split.onclick=()=>{pose=[[12,-12,0],[0,-42,0],[48,0,0],[0,0,32]];part.onchange();draw()};
function toggle(v){play=v;spin.textContent=v?'Pause':'Rotate'}
spin.onclick=()=>toggle(!play);
reset.onclick=()=>{pose=initial();part.selectedIndex=0;part.onchange();lamp.value=-35;shine.value=85;draw()};
canvas.onpointerdown=e=>{canvas.setPointerCapture(e.pointerId);toggle(false)};
canvas.onpointermove=e=>{if(canvas.hasPointerCapture(e.pointerId)){selected()[0]+=e.movementY*.45;selected()[1]+=e.movementX*.45;draw()}};
const u=k=>gl.getUniformLocation(p,k),rad=Math.PI/180;
function draw(){
 const ready=!!url && video.readyState>=2;
 if(ready)gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,video);
 gl.uniform1i(u('textured'),Number(ready));
 const w=canvas.width,h=canvas.height,s=.86*Math.min(w,h);
 gl.viewport(0,0,w,h);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
 gl.uniform2f(u('fit'),s/w,s/h);gl.uniform3fv(u('angles'),pose[0].map(a=>a*rad));
 gl.uniform2f(u('light'),lamp.value*rad,shine.value/100);
 ${JSON.stringify(ranges)}.forEach(({byteOffset,count},i)=>{
   gl.uniform3fv(u('partAngles'),pose[i+1].map(a=>a*rad));
   gl.drawArrays(gl.TRIANGLES,byteOffset/36,count);
 });
}
lamp.oninput=shine.oninput=draw;
new ResizeObserver(()=>{canvas.width=canvas.clientWidth*devicePixelRatio;canvas.height=canvas.clientHeight*devicePixelRatio;draw()}).observe(canvas);
function tick(t){if(play)selected()[1]+=(t-prev)*.028;if(play||url)draw();prev=t;requestAnimationFrame(tick)}
requestAnimationFrame(tick)
</script>`);
