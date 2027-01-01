// Preserve published chapter bookmarks, including control and lesson fragments.
function followModuleBookmark(){
 const [chapter,...path]=location.hash.slice(1).split('/')
 const id=chapter==='VideoToSignal'?'LumaProbe':chapter==='SignalToVideo'?'LumaDrive':
          chapter==='ShaderCult'?'ShaderRite':chapter==='ShaderCultCV'?'ShaderRiteCV':null
 if(id)history.replaceState(history.state,'','#'+[id,...path].join('/'))
}
followModuleBookmark()
window.addEventListener('hashchange',followModuleBookmark,true)
const db=@@DATA@@, keys=@@CHAPTERS@@, $=s=>document.querySelector(s), view=document.createElement('div'), no=i=>String(i+1).padStart(2,'0'), E=t=>String(t).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;')
const scope=@@SCOPE@@
const tutorials=@@TUTORIALS@@,tutorialImages=@@TUTORIALIMAGES@@
const lessonPatch=id=>id==='drum-visuals'?scope.patch:db[tutorials[id].key].patch
const score=@@SCORE@@
const pressure=@@PRESSURE@@
const labyrinth=@@LABDATA@@
@@LABSCRIPT@@
const lessonIds=['sdf',...Object.keys(tutorials),'blacker','druckkammer','labyrinth']
const lessonTitle=id=>id==='labyrinth'?'Fly through a fractal':id==='sdf'?'SDF Workshop':id==='druckkammer'?'Make mushrooms dance':id==='blacker'?'Sequence a music video':tutorials[id].title
const lessonIndex={labyrinth:'tutorials fly through a fractal the architecture of silence drum modulation camera labyrinth menger sponge mandelbulb drift formula one math ray marching clock groove',druckkammer:'tutorials make mushrooms dance techno druckkammer arcade fly agaric spots drums drift distance field sector pixelate scatter feedback split join',blacker:'tutorials sequence a music video blacker vespers drift clock kick snare chords harmony pitch vector scope warp color source arrangement distance field sdf noise blend color ramp feedback',sdf:'tutorials sdf workshop signed distance field ghost bloom tiles orbit mask svg'}
for(const [id,t] of Object.entries(tutorials)){
 const modules=lessonPatch(id).modules.map(n=>db[n.model]?.name||n.model)
 lessonIndex[id]=['tutorials',t.title,t.lead,modules.join(' '),t.steps.flat().join(' '),t.tip].join(' ').toLowerCase()
}
const streams=@@STREAMS@@
const panels={...db,...streams}
const keywords={
 TimeField:'tidal memory',Islands:'tidal memory connected components segmentation flood fill region tracking centroid time map',
 FormatMaster:'performance statistics GPU profiling frame p95 p99 targets decode uploaded fps skipped pipe ms/frame prefetch specialize preview paired FM scan',
 Plate:'preview aspect ratio landscape square portrait RINGS 16:9 4:3 1:1 3:4 9:16',Splice:'experimental windows tape loop',VideoSend:'spout windows syphon macos intel apple silicon linux pipewire dma-buf shm',VideoReceive:'spout windows syphon macos intel apple silicon linux pipewire dma-buf shm',
 Relief:'tidal memory molten tide',ReactionDiffusion:'tidal memory molten tide cellular current image processing',FlowField:'cellular current image processing',
 TileSampler:'quarter turn image processing',VideoQuantizer:'quarter turn image processing',
 ShaderRite:'glsl shadertoy custom shader buffer a 2-pass hot reload feedback mainimage maincv mainsound audio gpu',
 ShaderRiteAudio:'stereo fft spectrum waveform audio expander bpm clock gates telemetry hud rms peak',
 ShaderRiteCV:'glsl shadertoy expander chainable sidecar cv output bank smoothed slew',
 Scenes:'scene snapshot preset recall morph fade crossfade pads mpc launch cue learn automation drift score react hover preview note color palette',
 ScenesPlus:'scenes expander sidecar eight 8 more pads',
 ScenesPlus16:'scenes expander sidecar sixteen 16 more pads poly gates',
 TextCue:'text cue expander lrc srt lyrics subtitles timing sync trigger offset prog actv',
 Ascend:'pitch halo ascend piano keys note roll pitch gate velocity polyphonic music classic neon ribbon comet embers crystal rain radial latch live trace glow burst',
 VectorShape:'vector shape circle rectangle triangle polygon star ring rounded line arc cross',
 VectorSvg:'cv input position optimize connected cables vector svg import path emblem logo preset embedded nanosvg stroke fill',
 VectorMerge:'vector merge combine layers gate order painter vec',
 VectorSelect:'vector select selection range step random wave radial mask video attribute',
 VectorStyle:'vector style fill stroke outline opacity hsl color cap join miter bevel round attribute',
 VectorRender:'vector render rasterize video mask id distance field dist sdf jfa supersampling'
}
const searchIndex=Object.fromEntries(keys.map(k=>{
 const m=panels[k]
 return [k,[k,m.name,m.group,m.lead,keywords[k],...(m.examples||[]).map(e=>e[0]),...m.pins.flat(),...Object.values(m.ref||{}).map(r=>r[2])].join(' ').toLowerCase()]
}))
function chapterHeading(i){
 return `${no(i)} / ${keys.length} &nbsp; · &nbsp; ${E(panels[keys[i]].group)}`
}
function theiaGuide(){
 document.title='Theia and Spout · Signal Cult'
 view.innerHTML=`<div class="eyebrow">Theia · Windows</div><h1>Record a Theia patch in OBS Studio</h1>
 <div class="note"><b>Experimental</b> · Save a copy first. The bridge can freeze the picture or crash Rack.</div>
 <p class="lead">On Windows, use Theia Bridge to send the picture from Theia Output to a Spout application. Theia 2.0.0 and 2.1.0 work without a custom build.</p>
 <h2>Send the live picture from Rack</h2>
 <ol><li>Place <a href="#Splice">Theia Bridge</a> immediately to the right of Theia Output. Leave VIDEO IN empty for a one-way feed.</li>
 <li>Patch VIDEO OUT to IN on <a href="#VideoSend">Video Send</a>. To include Signal Cult effects, patch the last effect’s output to IN instead. Check the preview and look for <b>Sending</b>.</li>
 <li>Select the name shown under Sending in your Spout application. To check inside Rack, select that name in <a href="#VideoReceive">Video Receive</a> and patch OUT to <a href="#Monitor">Monitor</a>.</li></ol>
 <p>Change the gain on a Theia Proc feeding Output. The same change should appear in the receiver. The bridge carries live RGB. Route audio separately.</p>
 <h2>Record in OBS Studio</h2>
 <p>OBS records the live performance. You can skip <a href="#Recorder">Recorder</a> and Render take because a take cannot reproduce the live Theia picture.</p>
 <ol>
 <li>Install the <a href="https://github.com/Off-World-Live/obs-spout2-plugin/releases">Spout2 plugin for OBS Studio</a> for your OBS version, then restart OBS.</li>
 <li>In your OBS scene, choose <b>Sources → + → Spout2 Capture</b>. In the source properties, select the sender name shown under <b>Sending</b> in Video Send. Check that the OBS preview follows changes in Rack.</li>
 <li>Spout carries video only. Play a few notes in Rack and check the meters in the OBS <b>Audio Mixer</b>. If they stay still, add an audio source for Rack’s stereo mix, such as your audio interface’s loopback input if available.</li>
 <li>Click <b>Start Recording</b> in OBS, run the patch for ten seconds, then click <b>Stop Recording</b>. Open <b>File → Show Recordings</b> and play the clip to check the picture and sound before recording a full performance.</li>
 </ol>
 <details><summary>Alternative without the bridge</summary><p>An external app could capture the separate Theia Output window and publish it over Spout. This workaround is untested and can add latency.</p></details>
 <h2>Signal Cult → Theia</h2>
 <p>Theia Source loads images and video files. It cannot subscribe to <a href="#VideoSend">Video Send</a>. For live video in either direction inside Rack, see <a href="#Splice">Theia Bridge and the Tape Loop patch</a>.</p>`
}
const videoHelpIcons={
 locks:{icon:'@@ICON:lock@@', summary:'Keep selected controls fixed when you switch presets.'},
 cables:{icon:'@@ICON:cable@@', summary:'Read the cable pattern and sleeve markings to identify the signal.'},
 attributes:{icon:'@@ICON:account_tree@@', summary:'Use object or text attributes to vary a control across a scene.'},
 sharing:{icon:'@@ICON:cast@@', summary:'Connect a sender and receiver using Spout, Syphon or PipeWire.'},
 camera:{icon:'@@ICON:camera@@', summary:'Compare camera motion, object rotation and color palettes.'},
 signature:{icon:'@@ICON:compare@@', summary:'Slide between the original frame and five effects applied to it.'},
 cellular:{lesson:true, icon:'@@ICON:bubble_chart@@', summary:'Follow a kick from a growing pattern to the tiles along its contours.'},
 quarter:{lesson:true, icon:'@@ICON:rotate_90_degrees_ccw@@', summary:'Change STEPS to compare quarter turns with 45° turns.'},
 tidal:{lesson:true, icon:'@@ICON:tsunami@@', summary:'Use an island map to delay colors by different amounts.'},
 molten:{lesson:true, icon:'@@ICON:volcano@@', summary:'Reverse the height modulation to turn ridges into hollows on each beat.'},
 sockets:{icon:'@@ICON:my_location@@',summary:'Locate a control or its CV input on the panel and read the ranges in the reference table.'},
 modulation:{icon:'@@ICON:waves@@',summary:'Choose how an incoming voltage changes a parameter. Set the range, depth and offset.'},
 fields:{icon:'@@ICON:gradient@@',summary:'Use the brightness or a color channel of an image to vary a parameter across the frame.'}
}
function videoHelp(id,title,keywords,applies,content){
 SCManual.registerHelp(id,{title,keywords,...videoHelpIcons[id],example:videoExamples[id]||tutorialExamples[id],applies:page=>applies(page.id),
  html:()=>'<div class="video-content">'+content()+'</div>'})
}
videoHelp('cellular','Cellular Current walkthrough','GOTO RUN RST Cellular Current',()=>false,()=>`
  <p>Select a stereo device in Audio 2. Press Shift+1 and click RUN beside Result. Each kick injects fresh material into Bloom and makes the tiles swell. Watch the raw growth on Shift+0, then return to Shift+1 to see the triangles follow its contours.</p>
  <p>Undertow sends a vortex into Bloom. Trace reads the contours and sends MAG to SCL. ANGLE passes through Compass to ROT. Press Shift+7 and switch STEPS from 8 to 4 to hear the same beat while the triangles turn in 90° steps. Size and color remain continuous.</p>
  <details><summary>GOTO shortcuts</summary><p>Hold Shift and press 1 for Result and RUN/RST, 2 for Pulse 120, 3 for Kick, 4 for Bus, 5 for Bloom, 6 for Shoal, 7 for Compass, 8 for Undertow, 9 for Trace or 0 for Culture. Stop with RUN, then tap RST to start fresh.</p></details>
  <details><summary>Required modules</summary><p>Install the combined Signal Cult plugin for Drift and the video modules. Also use <a href="https://library.vcvrack.com/MindMeldModular/PatchMaster">PatchMaster</a>, <a href="https://library.vcvrack.com/VultModulesFree/Trummor2">Trummor²</a>, <a href="https://library.vcvrack.com/Fundamental/ADSR">ADSR</a>, <a href="https://library.vcvrack.com/Fundamental/VCA-1">VCA</a>, <a href="https://library.vcvrack.com/Core/AudioInterface2">Audio 2</a>, <a href="https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey">Inklen Cable Colour Key</a>, <a href="https://library.vcvrack.com/Stoermelder-P1/Glue">GLUE</a> and <a href="https://library.vcvrack.com/Stoermelder-P1/Goto">GOTO</a>.</p></details>`)
function cellularCurrent(){return `<h2>Cellular Current · Follow the kick</h2>
  <a class="cta" download="Cellular Current.vcv" href="data:application/json;base64,@@CELLULAR@@">Download Cellular Current.vcv ↓</a>
  <p>${current==='FlowField'?'Follow the vortex from Undertow into Bloom and watch the tile directions change.':'Watch the growth on Shift+0. Compare its contours with the triangles on Shift+1.'}</p>
  ${SCManual.helpButton("cellular")}`}
videoHelp('quarter','Quarter Turn walkthrough','GOTO RUN RST Quarter Turn',()=>false,()=>`
  <p>Choose your stereo output in Audio 2. Press Shift+1, then RUN beside the monitor. Every kick advances the pattern at 120 BPM. Press Shift+7 to find STEPS. Use Shift+2 for tempo, Shift+3 for the kick, Shift+4 for level, Shift+5 for the phase sequence, Shift+6 for Tile Sampler and Shift+8 for Noise.</p>
  <details><summary>Required modules</summary><p>Install the combined Signal Cult plugin for Drift and the video modules. Also use <a href="https://library.vcvrack.com/MindMeldModular/PatchMaster">PatchMaster</a>, <a href="https://library.vcvrack.com/VultModulesFree/Trummor2">Trummor²</a>, <a href="https://library.vcvrack.com/Fundamental/SEQ3">SEQ 3</a>, <a href="https://library.vcvrack.com/Fundamental/ADSR">ADSR</a>, <a href="https://library.vcvrack.com/Fundamental/VCA-1">VCA</a>, <a href="https://library.vcvrack.com/Core/AudioInterface2">Audio 2</a>, <a href="https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey">Inklen Cable Colour Key</a>, <a href="https://library.vcvrack.com/Stoermelder-P1/Glue">GLUE</a> and <a href="https://library.vcvrack.com/Stoermelder-P1/Goto">GOTO</a>.</p></details>
  <p>For color, patch FULL through <a href="#ColorRamp">Color Ramp</a> to RGB on Tile Sampler. Choose a multicolor gradient with linear interpolation. The Quarter Turn demo already has all three connections in place.</p>
  <p><strong>Change STEPS from 4 to 8 on Video Quantizer.</strong> Watch for diagonal wedges. With TURN at 360°, the angle now advances in 45° steps instead of 90°. HIGH gives eight sizes from 12.5% to 100%, and FULL picks eight shades along the gradient, including new colors between the original stops.</p>
  <p>Switch back to 4 and compare the same pattern. To see the angles more clearly, turn SCALE down to 0%. All wedges return to the same size while rotation and color still follow Noise.</p>`)
function quarterTurn(){return `<h2>Quarter Turn · Try STEPS = 8</h2>
  <a class="cta" download="Quarter Turn.vcv" href="data:application/json;base64,@@QUARTER@@">Download Quarter Turn.vcv ↓</a>
  <p>${current==='TileSampler'?'Turn SCALE down to zero. The wedges keep turning at a constant size.':'Raise STEPS from 4 to 8. The wedges now turn in 45° steps.'}</p>
  ${SCManual.helpButton("quarter")}`}
videoHelp('tidal','Tidal Memory walkthrough','GOTO RUN RST Tidal Memory',()=>false,()=>`
  <p>Select your stereo device in Audio 2, lower the volume and focus the rack. Press <b>Shift+1</b> and click <b>RUN</b>. At 120 BPM each kick feeds <a href="#ReactionDiffusion">Reaction Diffusion</a> and lifts the surface in <a href="#Relief">Relief</a>. Watch the highlights rise together while colors change at different times.</p>
  <p><a href="#Islands">Islands</a> sends RAND to the MAP input of <a href="#TimeField">Time Field</a>. Each island samples a different point in the last 20 frames. On <b>Shift+7</b>, turn DEPTH from +100% to zero to bring the colors back onto the beat. Restore +100% and compare the original colors on Shift+0 with the lit result on Shift+1.</p>
  <details><summary>Rack shortcuts and reset</summary><p>Use Shift with 1 Result and RUN/RST, 2 Pulse 120, 3 Kick, 4 Bus, 5 Lagoon, 6 Archipelago, 7 Echo, 8 Facets, 9 Prism or 0 Atlas. Stop with RUN, tap RST to clear tracking and delay, then start again.</p></details>
  <details><summary>Required modules</summary><p>Install the combined Signal Cult plugin for Drift and the video modules. Also use <a href="https://library.vcvrack.com/Fundamental/Push">VCV Push</a>, <a href="https://library.vcvrack.com/Fundamental/LFO">LFO</a>, <a href="https://library.vcvrack.com/MindMeldModular/PatchMaster">PatchMaster</a>, <a href="https://library.vcvrack.com/VultModulesFree/Trummor2">Trummor²</a>, <a href="https://library.vcvrack.com/Fundamental/ADSR">ADSR</a>, <a href="https://library.vcvrack.com/Fundamental/VCA-1">VCA</a>, <a href="https://library.vcvrack.com/Core/AudioInterface2">Audio 2</a>, <a href="https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey">Inklen Cable Colour Key</a>, <a href="https://library.vcvrack.com/Stoermelder-P1/Glue">GLUE</a> and <a href="https://library.vcvrack.com/Stoermelder-P1/Goto">GOTO</a>.</p></details>`)
videoHelp('molten','Molten Tide walkthrough','GOTO RUN RST Molten Tide',()=>false,()=>`
  <p>Select a stereo device in Audio 2. Press Shift+1 and click RUN beside Result. Each kick feeds Reaction Diffusion and raises the copper ridges in Relief. Compare the raw growth on Shift+0 with the lit surface on Shift+1.</p>
  <p>Press Shift+6 and drag the HEIGHT ring below zero. Watch each hit push the surface inward. The light sweeps out and back in eight seconds, or four bars at 120 BPM. If you change tempo, set the LFO frequency in Hz to BPM divided by 960.</p>
  <details><summary>GOTO shortcuts</summary><p>Hold Shift and press 1 for Result and RUN/RST, 2 for Pulse 120, 3 for Kick, 4 for Bus, 5 for Culture, 6 for Emboss, 7 for Orbit, 8 for Oxide, 9 for Patina or 0 for Height. Stop with RUN and tap RST to reseed the pattern.</p></details>
  <details><summary>Required modules</summary><p>Install the combined Signal Cult plugin for Drift and the video modules. Also use <a href="https://library.vcvrack.com/Fundamental/Push">VCV Push</a>, <a href="https://library.vcvrack.com/Fundamental/LFO">LFO</a>, <a href="https://library.vcvrack.com/MindMeldModular/PatchMaster">PatchMaster</a>, <a href="https://library.vcvrack.com/VultModulesFree/Trummor2">Trummor²</a>, <a href="https://library.vcvrack.com/Fundamental/ADSR">ADSR</a>, <a href="https://library.vcvrack.com/Fundamental/VCA-1">VCA</a>, <a href="https://library.vcvrack.com/Core/AudioInterface2">Audio 2</a>, <a href="https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey">Inklen Cable Colour Key</a>, <a href="https://library.vcvrack.com/Stoermelder-P1/Glue">GLUE</a> and <a href="https://library.vcvrack.com/Stoermelder-P1/Goto">GOTO</a>.</p></details>`)
function tidalMemory(){
 return `<h2>Tidal Memory · One kick, many delays</h2>
  <a class="cta" download="Tidal Memory.vcv" href="data:application/json;base64,@@TIDAL@@">Download Tidal Memory.vcv ↓</a>
  <p>${{Islands:'Compare two islands. Their RAND values give them different delays.',TimeField:'Reduce DEPTH to zero. The colors fall back onto the beat.',ReactionDiffusion:'Compare Shift+0 and Shift+1. Follow the same kick from the growing pattern to the lit surface.',Relief:'Watch the highlights rise together while the colors change at different times.'}[current]}</p>
  ${SCManual.helpButton("tidal")}`
}
function moltenTide(){
 return `<h2>Molten Tide · Light the beat</h2>
  <a class="cta" download="Molten Tide.vcv" href="data:application/json;base64,@@MOLTEN@@">Download Molten Tide.vcv ↓</a>
  <p>${current==='Relief'?'Reverse HEIGHT and watch the copper ridges sink on each kick.':'Watch each kick seed the raw pattern on Shift+0, then compare the relief on Shift+1.'}</p>
  ${SCManual.helpButton("molten")}`
}
function streamGuide(k){
 if(k==='ShaderRite'){
  document.title=streams[k].name+' · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>${streams[k].name}</h1>
   <p class="lead">Run Shadertoy-compatible GLSL inside VCV Rack — with <strong>Common</strong> and four independent feedback buffers, four video inputs (<code>iChannel0..3</code>), up to 40 CV parameters (<code>iParam[0..39]</code>), live <code>.glsl</code> hot-reload, optional 32-channel CV outputs and stereo GPU audio (<code>mainSound</code>).</p>
   <template data-panel></template>
   <h2>Start with a working shader</h2>
   <ol><li>Connect OUT to Monitor and select <strong>Signal Plasma</strong> under Presets. The pattern should move without a video input.</li><li>Click the pencil. The Image tab contains the fragment shader. Change a constant or color and press <strong>Ctrl+Enter</strong> (Compile). The monitor updates when compilation succeeds. A compiler error appears in the status area and the previous valid program remains active.</li><li>Patch an LFO into P1 and start with a small positive Influence. A parameter changes only when the shader reads it.</li></ol>
   <h2>Signal Cult I/O &amp; uniforms</h2>
   <p>Write standard Shadertoy <code>void mainImage(out vec4 fragColor, in vec2 fragCoord)</code>. Available uniforms: <code>iResolution</code>, <code>iTime</code>, <code>iElapsed</code> (seconds since reset, paused by HOLD and independent of Speed), <code>iTimeDelta</code>, <code>iFrame</code>, <code>iChannel0..3</code>, <code>iChannelResolution[4]</code>, <code>iChannelConnected</code> (vec4), <code>iBufferA</code>, <code>iBufferB</code>, <code>iBufferC</code>, <code>iBufferD</code> and <code>iFeedback</code>, <code>iParam[0..39]</code> (0–1; 0–7 onboard, 8–39 from chained <a href="#ShaderRiteCV">Shader Rite CV</a>; <code>uParam0..7</code> alias <code>iParam[0..7]</code>), <code>uSpeed</code> and <code>uReset</code>.</p>
   <p>Optional passes: <code>float mainCV(int ch)</code> (channels 0–31 for <a href="#ShaderRiteCV">Shader Rite CV</a>; leave empty for automatic Image or Buffer A–D probes) and <code>vec2 mainSound(int samp, float time)</code> for stereo ±5 V audio on <strong>L</strong> and <strong>R</strong>. Use <strong>File → Export &amp; link .glsl</strong> to edit externally with <code>//@common</code>, <code>//@bufferA</code> through <code>//@bufferD</code>, <code>//@image</code>, <code>//@cv</code> and <code>//@sound</code> markers and automatic hot-reload. <a href="#Recorder">Recorder</a> rebuilds the buffer histories when replaying a take.</p>
   <p>Shader Rite supplies the Shadertoy entry point and common uniforms. Assign Rack controls through <code>iParam</code>. <code>iMouse</code> is zero, <code>iChannelTime</code> follows shader time and <code>iDate</code> uses a fixed date with shader time. For Shadertoy imports, replace buffer channel references with the matching named sampler. The four <code>iChannel</code> inputs always refer to Rack cables.</p>
   <h2>Choose a preset</h2><p>For <strong>Telemetry · Stereo HUD</strong>, dock <a href="#ShaderRiteAudio">Shader Rite Audio</a> on the left. Its chapter lists all 40 controls and 32 CV outputs.</p>
   <ul><li><strong>Signal Plasma</strong> and <strong>Raymarching Monolith</strong> generate moving 2D and 3D images.</li><li><strong>Buffer A · Ink Trails</strong> and <strong>Buffer A · Wave Tank + CV</strong> demonstrate persistent state and simulation-driven CV.</li><li><strong>Chroma Warp &amp; Glitch</strong> and <strong>Kaleidoscope Tunnel</strong> use an image connected to CH 0.</li><li><strong>1-Frame Feedback Mirror</strong> uses the previous Image output.</li><li><strong>CV &amp; Sound Synth Lab</strong> demonstrates custom voltage and stereo audio generation.</li></ul>
   <h2>Common and four independent buffers</h2>
   <p>Open the pencil editor. Put shared GLSL constants, structures and functions in <strong>Common</strong>. Shader Rite includes that code before each active buffer, Image, CV and Sound. Keep entry points in their own tabs. Each buffer uses the same <code>mainImage</code> signature as Image.</p>
   <p>Render order is <strong>A → B → C → D → Image</strong>. An earlier buffer supplies its current result. The current buffer and later buffers supply the previous frame if their own feedback is enabled. Missing history reads opaque black. For example, C reads the new A and B, its own previous C and the previous D. Image, CV and Sound can read all four current results.</p>
   <p>In each buffer <code>iFeedback</code> reads that buffer’s own previous frame. Image has a separate feedback switch. Right-click Shader Rite and open a buffer submenu to switch <strong>Enable pass</strong> or <strong>1-frame feedback</strong>. Turning the pass off keeps the code and frees its textures. Turning feedback off keeps the current output and removes its history. Each feedback buffer uses two RGBA16F textures, about 32 MiB at 1080p. A pass without feedback uses one.</p>
   <p>Adding code to an empty buffer enables it on Apply. RST clears all histories and restarts time. HOLD freezes the simulation. Resizing starts new histories. The panel button and BUF A jack still refer to A. To display another result, sample it in Image. With an empty CV tab you can choose Image or any buffer under <strong>Auto-CV probe source</strong>.</p>
   <h2>Try Four Echoes</h2>
   <ol><li>Select <strong>Four Echoes</strong> and connect OUT to Monitor. P1–P4 set the trail lengths for red, turquoise, blue and amber. P5–P8 adjust orbit radius, width, twist and glow.</li><li>Right-click → Buffer B → turn off 1-frame feedback. Only the turquoise trail collapses to a moving point. Enable feedback again and watch the trail grow back.</li><li>Open Common and find <code>echoTrail</code>. Each of the four buffer tabs calls this function. Change the radius there and press Ctrl+Enter to move all four orbits.</li></ol>
   <h2>Work in an external editor</h2><p>Use File to link a .glsl file or export and link the current shader. Save changes in your external editor to trigger a reload. A single-pass file can contain just <code>mainImage</code>. For multi-pass files use the section markers listed above. The file limit is 513 KiB and each shader pass is limited to 64 KiB. Shader code is stored in the patch, so the linked file is optional for playback on another system.</p>
   <p>Keep the optional first line <code>//@shadercult 010</code> when editing an exported file. The three digits switch Buffer A, Image feedback and probing Buffer A instead of Image on (1) or off (0). This example enables only Image feedback. Extended exports use ten digits. The third digit selects the CV source (0 for Image, 1–4 for A–D). Digits 4–6 enable B, C and D. The last four digits switch feedback for A–D. Files without flags start with feedback on for each populated buffer. A section marker ending in <code>// sc-eol</code> preserves a pass that had no final newline. The file limit includes these markers. Export checks the complete file before replacing your existing copy.</p>
   <p>Hot-reload retries failed reads. Apply merges edits made in different tabs. If the same pass changed externally, copy your edits before reopening the editor to resolve the conflict.</p>
   <p>CV and Sound can read connected video inputs without a Monitor, even when you scroll away from Shader Rite. Rack must keep processing graphics frames. Slow or suspended graphics updates can interrupt GPU audio. Reset, bypass, disconnecting both audio outputs, changing the sample rate or replacing the Sound code clears queued samples and restarts the Sound sample counter.</p>
   <h2>Example 1 · CV-modulated video shader</h2>
   <p>Connect <a href="#Pattern">Pattern</a> to <strong>CH 0</strong>, <strong>OUT</strong> to <a href="#Monitor">Monitor</a> and an LFO to <strong>P1</strong>:</p>
   <pre><code>void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    uv.x += sin(uv.y * 12.0 + iTime * 2.0) * 0.08 * iParam[0];
    fragColor = texture(iChannel0, clamp(uv, 0.0, 1.0));
}</code></pre>
   <h2>Example 3 · Stereo synthesizer</h2><p>In the Sound tab, enter the function below. Connect L and R to a stereo mixer with its levels turned down, then raise the levels gently. P1 sweeps the oscillator from 110 to 440 Hz. The second oscillator is slightly detuned.</p>
   <pre><code>vec2 mainSound(int samp, float time) {
    float hz = mix(110.0, 440.0, iParam[0]);
    return 0.1 * sin(6.2831853 * hz * time * vec2(1.0, 1.005));
}</code></pre>
   <h2>Example 2 · 2-Pass Buffer A trail + CV output</h2>
   <p>Enable <strong>BUF A</strong>, dock <a href="#ShaderRiteCV">Shader Rite CV</a> on the right, and patch <strong>O1</strong> into a filter or oscillator:</p>
   <pre><code>//@bufferA
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 uv = fragCoord / iResolution.xy;
    vec4 prev = (uReset &gt; 0) ? vec4(0.0) : texture(iBufferA, uv) * mix(0.8, 0.98, iParam[0]);
    fragColor = max(prev, texture(iChannel0, uv));
}
//@image
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    fragColor = texture(iBufferA, fragCoord / iResolution.xy);
}
//@cv
float mainCV(int ch) {
    return texture(iBufferA, vec2((float(ch % 8) + 0.5) / 8.0, 0.5)).r;
}</code></pre>
   <h2>Learn GLSL &amp; Shadertoy</h2>
   <p>This manual only covers Signal Cult’s inputs, outputs and multi-pass workflow. For GLSL itself, use these free standard references:</p>
   <ul>
    <li><a href="https://www.shadertoy.com/" target="_blank" rel="noopener">Shadertoy</a> — live browser playground and thousands of open shader examples.</li>
    <li><a href="https://thebookofshaders.com/" target="_blank" rel="noopener">The Book of Shaders</a> — interactive step-by-step introduction to fragment shaders.</li>
    <li><a href="https://iquilezles.org/articles/" target="_blank" rel="noopener">Inigo Quilez · Articles</a> — standard reference for 2D/3D distance fields and raymarching.</li>
    <li><a href="https://www.khronos.org/opengl/wiki/OpenGL_Shading_Language" target="_blank" rel="noopener">Khronos OpenGL GLSL Wiki</a> — official language specification and built-in functions.</li>
    <li><a href="https://www.youtube.com/watch?v=f4s1h2YETNY" target="_blank" rel="noopener">Kishimisu — An introduction to Shader Art Coding (YouTube)</a> — concise visual walkthrough in Shadertoy.</li>
   </ul>`
  return
 }
 if(k==='ShaderRiteAudio'){
  document.title=streams[k].name+' · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>${streams[k].name}</h1>
   <p class="lead">Dock this 12 HP analyser directly to the left of <a href="#ShaderRite">Shader Rite</a>. Up to four <a href="#ShaderRiteCV">Shader Rite CV</a> banks fit on the right.</p>
   <template data-panel></template>
   <h2>Try Telemetry in Rack</h2>
   <ol><li>Select <strong>Telemetry · Stereo HUD</strong> on the host. Connect OUT to Monitor. Keep your normal audio routing and tap the stereo master at L and R. The two strips scroll up with the newest peaks at the bottom. Pan a voice left to see the traces separate.</li>
   <li>Feed CLOCK one pulse per beat. Read BPM above the meters and beat 1–16 below. Patch drums to GATE 1–5. The six lamps show clock and gates. The right dials show RMS as arcs and peaks as needles. The top strip shows frequency from low to high.</li>
   <li>Patch an LFO to P2, then drag the outer Influence ring up. Watch the rings tilt. Patch video to CH 0 for a backdrop. HOLD pauses capture and motion, RST clears history and the beat count.</li></ol>
   <h2>Control the rings</h2><p>P1–P8 adjust orbit, tilt, zoom, spacing, spin speed, segment count, HUD intensity and colour. At the centre of P8 the accent is red. Turn left for white or right for turquoise.</p>
   <p>The bottom bars show P9–P40 in order. Each bank controls rings 1–8 from the centre out. Bank 1 offsets radius, bank 2 changes tilt, bank 3 sets thickness and bank 4 shifts rotation. Each knob has its own signed CV Influence.</p>
   <h2>Return analysis to Rack</h2><p>Use 0–10 V on the CV expanders. Values update at video rate with readback latency and optional smoothing. Use the original clock for timing.</p>
   <ul><li>Bank 1 sends stereo pairs for peak, RMS, peaks at ⅛ and ¼ of the history.</li><li>Bank 2 sends eight spectral magnitudes at octave intervals from 62.5 Hz to 8 kHz, taking the stronger channel.</li><li>Bank 3 sends the clock and five gate envelopes, BPM divided by 300 (clipped at 1) and beat divided by 16.</li><li>Bank 4 sends eight peak taps at intervals of ⅛ of the history, newest first.</li></ul>
   <h2>GLSL audio inputs</h2><p><code>iAudioConnected</code> is 1 with an active feed. Undocked data reads zero. <code>iWave(age)</code> returns signed L/R samples over the latest 1024 samples. <code>iHistory(age)</code> returns stereo peaks in 1024 bins across one second (up to 192000 samples). Age runs from 0 (newest) to 1 (oldest).</p>
   <p><code>iSpectrum(hz)</code> reads stereo magnitudes from a 2048-sample Hann FFT. <code>iPeak</code> and <code>iRMS</code> are stereo levels over the same window. <code>iGate[0..5]</code> holds the clock and gate envelopes. <code>iBPM</code> and <code>iBeat</code> report tempo and beat.</p>`
  return
 }
 if(k==='ShaderRiteCV'){
  document.title=streams[k].name+' · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>${streams[k].name}</h1>
   <p class="lead">16 HP chainable sidecar docked to the right of <a href="#ShaderRite">Shader Rite</a> (or another Shader Rite CV). Chain up to four units for +32 CV inputs (<code>iParam[8..39]</code>) and 32 smoothed shader CV outputs.</p>
   <template data-panel></template>
   <h2>Try it in Rack</h2><p>Dock Shader Rite CV to the right of <a href="#ShaderRite">Shader Rite</a> and confirm the bottom badge reads <strong>BANK 1 · P9–P16</strong>. Dock up to three more units to extend to <strong>BANK 4 · P33–P40</strong>.</p>
   <p>Patch any output <strong>O1–O8</strong> into another module (or back into Shader Rite). Without custom code in the <strong>CV</strong> tab, Shader Rite automatically probes Image or Buffer A–D luminance and RGB. Click the bottom-right button to switch voltage range (<strong>0..10V</strong>, <strong>±5V</strong>, <strong>±10V</strong>) and right-click for output slew smoothing.</p>`
  return
 }
 if(k==='Mesh'){
  document.title=streams[k].name+' · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>${streams[k].name}</h1>
   <p class="lead">Load static or animated binary glTF (.glb) models into a transparent 3D video layer — with PBR materials, normal/emissive/AO maps, skeletal skinning, morph targets, CV-controlled playback, four VIDEO modes, 3D render passes and 1-frame optical feedback.</p>
   <template data-panel></template>
   <h2>Try it in Rack</h2><p>Connect OUT to <a href="#Monitor">Monitor</a> and <a href="#Pattern">Pattern</a> to VIDEO. Load a GLB and turn MOVE X: the model moves across the monitor while its preview tile stays centered. Open the Material menu to try <strong>Base color</strong>, <strong>Emissive / Screen</strong>, <strong>Reflection / MatCap</strong> and <strong>Vertex displacement</strong>.</p>
   <p>With an animated GLB, pick a clip on the lower-right selector, adjust <strong>SPEED</strong> or set SPEED to 0× and patch an LFO into <strong>PHASE</strong> to scrub directly. Right-click Mesh to switch <strong>Render pass</strong> (Beauty, Depth, Normals for <a href="#Relief">Relief</a>, or Part / Material ID for <a href="#Islands">Islands</a>), toggle <strong>Wireframe / Points</strong>, enable <strong>Video delay (1 frame · feedback)</strong> for recursive CRT loops, or open <strong>Model info</strong> to inspect all scenes, materials, animations, skins, morph targets and cameras.</p>
   <p>Each jack beside a knob accepts −10 to +10 V. Dock <a href="#MeshCV">Mesh CV</a> directly to the right for CV control of clips, parts, polyphonic morph targets, displacement, emissive gain, explode, FOV and 3D slicing.</p>
   <h2>Animate a GLB</h2><p>Choose an animation clip using the Clip and Sync selector. Off displays the rest pose. Loop repeats the clip, Ping-Pong alternates forward and backward playback and One-shot stops at the end. Use RST to retrigger. In the same menu, choose Clock sync (Format Master) to span a chosen number of master clock pulses, or Free to use SPEED. Clip crossfade blends between animations with a transition of up to one second. When synced, RST starts a new traversal at the current clock position. One-shot holds the last frame until retriggered. Mesh supports up to 4,096 clips, 64 active joints per skin and 32 morph targets per primitive, including sparse position and normal deltas. The camera fits the default pose, then stays fixed during animation. Expanded morph deltas have a combined 512 MiB limit.</p>
   <h2>Use video as part of the model</h2><ul><li><strong>Base color</strong> applies video to the chosen material's surface color.</li><li><strong>Emissive / Screen</strong> uses video as self-lit content. In your 3D editor, name a material <code>SC_DISPLAY_01</code> and map its UVs to the full picture. Mesh automatically selects materials named <code>SC_DISPLAY_*</code>.</li><li><strong>Reflection / MatCap</strong> uses video to vary the reflected appearance.</li><li><strong>Vertex displacement</strong> uses the picture to move geometry. Use Mesh CV to vary displacement.</li></ul><p>To feed a screen back into itself, enable Video delay (1 frame · feedback), connect OUT through an effect to VIDEO and choose Emissive / Screen. Use Clear feedback history for a fresh start.</p>
   <h2>Render a different view</h2><p>Right-click and choose Render style for Solid, Wireframe or Points. Render pass changes the single OUT jack between Beauty (RGBA), Depth, Normals and Part / Material ID. Try Beauty on Monitor, then compare the depth and normals from the same camera. Use Model info to check the selected scene, material properties, skin and animation names. Mesh supports PBR metallic-roughness materials, UV0/UV1, normal, emissive and ambient occlusion maps, alpha masking and alpha blending.</p>
   <h2>Moving a patch</h2><p>The patch stores the model path, active glTF scene index, part, material, animation and reflection multipliers. Keep the GLB file with the patch and load it again if you move it. If loading fails, the patch keeps the selection. Use Load GLB to locate the moved file. Mesh restores valid scene, object, material and animation indices. Check PART when reopening older patches with several objects sharing one material. Mesh now lists the children of a branching root independently of its material count. Click the status strip or use the context menu to restore the built-in Signal Cult logo.</p>`
  return
 }
 if(k==='MeshCV'){
  document.title=streams[k].name+' · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>${streams[k].name}</h1>
   <p class="lead">12 HP expander placed immediately to the right of <a href="#Mesh">Mesh</a>. Adds dedicated CV control for animation clips, visible objects, polyphonic morph targets, vertex displacement, emissive glow, normal explode, camera FOV and a 3D slice plane.</p>
   <template data-panel></template>
   <h2>Try it in Rack</h2><p>Place Mesh CV directly to the right of <a href="#Mesh">Mesh</a> and confirm the bottom badge reads <strong>MESH LINKED</strong>. Patch a drum envelope into <strong>EXPLODE</strong> with +40% Influence, or sweep <strong>SLICE</strong> downward to cut straight through the 3D geometry. On a model with blendshapes, patch a 4-channel polyphonic CV cable into <strong>MORPH</strong> to drive Morph Targets 1–4 independently.</p>
   <p><strong>CLIP</strong> and <strong>PART</strong> stay out of the way at 0% (unpatched) so Mesh’s own selectors remain in control; turning either knob above 0% or patching CV takes over seamlessly. Clip switches automatically use Mesh’s configured <strong>Clip crossfade</strong>. Bypass Mesh CV to return control to Mesh. Re-enable the expander to restore modulation. Every expander parameter and CV lane is captured and replayed deterministically by <a href="#Recorder">Recorder</a>.</p>
   <p>Each jack accepts −10 to +10 V.</p>`
  return
 }
 if(k==='Scenes'){
  document.title='Scenes · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>Scenes</h1>
   <p class="lead">Eight pads remember how your video patch is set. Tap one to cut or fade to that look, by hand, on the beat or together with Drift.</p>
   <template data-panel></template>
   <h2>Try it in Rack</h2><p>Press LEARN and move two knobs on any video module. Switch LEARN off, press STORE and pad 1. Move the knobs again, press STORE and pad 2. The picture now changes with the pads.</p>
   <h2>Play the three starter patches</h2>
   <p>These are silent studies. Start the engine with RUN beside the monitor. RST realigns both clocks. Press RUN again to stop. Audio 2 has no device selected. The two VCA outputs carry silence.</p>
   <p><b>Shift+1</b> shows the monitor and transport. <b>Shift+2</b> takes you to Drift, <b>Shift+5</b> to the pads and <b>Shift+6</b> to Pattern or Blend+.</p>
   <p>Install <a href="https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey">Cable Colour Key</a>, <a href="https://library.vcvrack.com/MindMeldModular/PatchMaster">PatchMaster</a>, <a href="https://library.vcvrack.com/Stoermelder-P1/Glue">GLUE</a>, <a href="https://library.vcvrack.com/Stoermelder-P1/Goto">GOTO</a>, <a href="https://library.vcvrack.com/Fundamental/Push">Push</a> and <a href="https://library.vcvrack.com/Fundamental/VCA">VCA-2</a> alongside Signal Cult.</p>
   <h3>Track to Picture</h3><p>Start RUN and watch the first two pads for ten seconds. The bundled gates on Drift track 8 select matching pads. If several gates rise together, the lowest stored channel wins. GRID BEAT waits for the next beat. Unplug PADS to try the other looks by hand.</p>
   <a class="cta" download="Scenes - Track to Picture.vcv" href="data:application/json;base64,@@TRACKPICTURE@@">Download Track to Picture</a>
   <h3>Picture to Track</h3><p>Start RUN, tap Stripes and watch the bank on Drift. SCENE sends the requested slot to WT before the bar. At the next bar the picture changes and Drift recalls slot 2. Store the Drift slot first when editing a pair. STORE also activates the picture pad.</p>
   <a class="cta" download="Scenes - Picture to Track.vcv" href="data:application/json;base64,@@PICTURETRACK@@">Download Picture to Track</a>
   <h3>Two layers on Blend+</h3><p>Hover over Screen while Rings is active. Look for the target opacity, blend mode, mute, solo and group. Start RUN and tap Screen. The switches and menu change on the beat. The stripes fade in over two beats. Tap Difference for a hard cut.</p>
   <figure><img style="width:100%" src="${streams[k].mixPreview}" alt="Rack shows the Screen pad targets on the first two Blend+ strips."><figcaption>A short line links a displaced value to its control when adjacent labels would overlap.</figcaption></figure>
   <a class="cta" download="Scenes - Blend Plus.vcv" href="data:application/json;base64,@@SCENEMIX@@">Download the Blend+ study</a>
   <h2>See what a pad does</h2>
   <figure><img style="width:100%" src="${streams[k].preview}" alt="The mouse rests on the Drop pad. Colored discs over the knobs of Pattern and Feedback show the values they will move to."><figcaption>Drop would move seven knobs. The first scene is still playing.</figcaption></figure>
   <p>Rest the mouse on a pad. A disc in its color floats over each control and shows the value it will reach. The arc runs from the current position to the target. A thin ring marks a control that belongs to the scene and already has the right value. Arrows at the edge of the window point to modules outside the view. The tooltip shows the name and your note.</p>
   <h2>Names, notes and colors</h2><p>Right-click a pad. Pads start gray. The palette begins with seven cable colors. Own color adds an entry. Edit palette changes an existing one, together with the pads that use it. Changed entries show their hex value. The active pad and the names of stored pads stay lit in a dark room.</p>
   <h2>Cables on learned knobs</h2><p>A patched knob normally follows its cable alone, so a scene could not move it. LEARN asks whether to add the cable to the knob instead. Accept to keep both. See <a href="#cv">CV modulation</a>. To change how strongly a cable acts in each scene, run it through REACT A or B. Influence is not part of a scene.</p>
   <h2>With Drift and Score</h2><p>Give Scenes and Drift the same clock and reset. Connect the SCENE output to WT on Drift, set the WT assignment to Scene and choose the same grid on both. Use BEAT for a shared pulse or BAR when Drift also counts four quarter notes per bar. Scenes always counts four clock pulses per bar. A pad then queues picture and music together. A pad whose number is empty in Drift changes only the picture. After using HOLD in Drift, send a reset to line up the bars. For Score, send its current-section through the CV output to the SCENE input and choose the number of sections in the panel menu.</p>
   <h2>More than eight scenes</h2><p>Dock <a href="#ScenesPlus">Scenes + 8</a> or <a href="#ScenesPlus16">Scenes + 16</a> on the right. Combine them in a row for up to 40 pads. Scenes stores everything, so an expander can be removed and added again without losing its scenes. Storing, learning, names and colors all support undo.</p>
   <h2>Not part of a scene</h2><p>Scenes learns controls of Signal Cult Video modules except <a href="#FormatMaster">Format Master</a> and <a href="#Recorder">Recorder</a>. Bypass, cables and loaded files stay as they are. A knob mapped with MIDI-Map or another Scenes module stays with its first owner.</p>`
  return
 }
 if(k==='ScenesPlus'||k==='ScenesPlus16'){
  const large=k==='ScenesPlus16'
  document.title=streams[k].name+' · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>${streams[k].name}</h1>
   <p class="lead">${large?'Sixteen more pads with their own polyphonic gates':'Eight more pads'} for <a href="#Scenes">Scenes</a>.</p>
   <template data-panel></template>
   <h2>Docking</h2><p>Place the module directly to the right of Scenes or another Scenes expander. Until then the panel reads PLACE ME RIGHT OF SCENES. Numbers continue across the row, up to 40 pads in total.</p>
   <p>The scenes themselves live in Scenes and belong to their number. If you rearrange the row, the pads are numbered again and show the scenes for their new numbers. Removing or bypassing an expander silences its pads and keeps their scenes in the patch.</p>
   <h2>Try it in Rack</h2><p>Dock the module, press STORE on Scenes and choose a pad here. ${large?'Send a polyphonic gate cable to PADS and give channel 1 a trigger. It plays the first pad on this panel.':'Switch between this pad and pad 1. Drift would hear the same scene number for pads 1 and 9.'}</p>`
  return
 }
 const examples={
  "AS-01": [
    "Petal Voice - AS-01",
    "Turn X and Y voltages into a glowing trace. Z controls the intensity.",
    "Press RUN and watch the grid change at Shift+5. Toggle Skip Off to let the grid disappear once per cycle. Raise Decay to leave a longer trail."
  ],
  "VectorMotion": [
    "Petal Voice - Vector Motion",
    "Move the anchor points of a vector path before you draw or play it.",
    "Press RUN and watch the six petals bend on the XY scope. Reduce Jitter to zero and raise Orbit to isolate the circular motion. Listen for changes as Scan follows the curve."
  ],
  "SdfToVec": [
    "Five Islands - Morph All",
    "Extract vector outlines from a signed distance field.",
    "Press RUN. In Morph All, Mix sweeps through the five outlines. Select Pick A and turn ID A to hear individual shapes. Switch back to Morph All to reconnect the sweep."
  ]
}
 if(Object.hasOwn(examples,k)){
  const [file,lead,exercise]=examples[k],m=streams[k]
  document.title=m.name+' · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>${m.name}</h1>
   <p class="lead">${lead}</p><template data-panel></template>
   <h2>Try it in Rack</h2><button class="cta" onclick="download('${k}')">${file} ↓</button>
   <p>Start at low volume and choose a device in Audio 2. ${exercise}</p>${libraryLinks(m.patch)}`
  return
 }
 if(k==='Scan'){
  const m=streams[k]
  document.title='Scan · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>Scan</h1>
   <p class="lead">Play a contour as a note. Change the shape to change the timbre while the keyboard controls the pitch.</p>
   <template data-panel></template>
   <h2>Try it in Rack</h2>
   <button class="cta" onclick="download('Scan')">VEC and DIST · Scan ↓</button>
   <p>Start at low volume. Choose a device in <a href="https://library.vcvrack.com/Core/AudioInterface2">Audio 2</a>. Press RUN on HEAR to open the listening mixer. RST restarts the phase and the project clock. Both scopes run even while muted.</p>
   <p>Turn MIX left to hear Circle from <a href="#VectorShape">Shape</a>. Switch to Star and watch the XY trace gain corners. Turn MIX right to hear a horizontal slice of Distance map from <a href="#VectorRender">Vector Render</a>. Sweep Position. A circular path around a centered circle can produce almost constant voltage.</p>
   <p>Set channel 1 of Pitch 1 to +1 V and watch 261.63 Hz double to 523.25 Hz. Replace the yellow cable with a keyboard pitch output to play notes. Use an envelope and VCA after Scan for articulation.</p>
   <p>Shift+1 HEAR · Shift+6 Contour voice · Shift+7 XY scope · Shift+8 DIST scope · Shift+9 Listen</p>
   ${libraryLinks(m.patch)}`
  return
 }
 if(streams[k].group==='Vector'){
  const [lead,exercise]={
   TextCue:['Left-docked expander for Text that loads .lrc lyrics, .srt subtitles or plain text lines and drives Text by project time or trigger pulses.','Dock Text Cue directly to the left of Text until both seam LEDs glow red and Text shows < CUE. Click Load .lrc / .srt to import a timed file (or switch to Trigger mode for manual stepping). Patch TRIG into a visual effect envelope or ACTV into a gate to sync visuals to each line.'],
   VectorText:['Shape editable text into vector characters, words, lines or blocks before converting it to pixels.','Enter MOON LIGHT. Set Group By to Word. On Vector Transform switch to ATTR, choose Word under Rotate and raise the outer ring slightly. The two words turn around separate centers. Return to Character and sweep Reveal to uncover one cluster at a time.'],
   Ascend:['Turn up to 16 pitch and gate pairs into moving notes. The gate sets the duration and each channel can draw a different path.','Patch a polyphonic pitch and gate pair. Hold a chord, choose Ribbon and Trace, then patch a slow ±5 V LFO to Bend. Drag its outer ring to +20%. Each new section follows the LFO while the older sections travel on. Switch to Live to move each entire held note.'],
   VectorShape:['Create a single procedural outline in the center of the canvas — closed shapes or open stroked paths.','Start with Circle and raise Radius to 0.3. Switch to Star or Polygon, adjust Sides and Detail, or choose Line or Arc to see open stroked paths rendered directly.'],
   VectorSvg:['Load an external SVG file or pick a built-in preset to feed multi-shape vector artwork into the VEC pipeline.','Pick Signal Emblem from the artwork selector or click the folder icon to embed a local .svg file in the patch. Check the result in the panel preview. With Grouping set to Per Shape, route VEC through Vector Transform and map Index to Rotate so each element turns around its own center.'],
   VectorArray:['Repeat the incoming scene while sharing the original geometry.','With the default 8 columns and 8 rows, count eight circles across and eight down. Switch to Radial for a ring of eight. Raise Columns to 16.'],
   VectorMerge:['Combine up to four VEC scenes in painter’s order with per-layer toggles, CV gates and a normalized layer attribute (spread across active layers).','Connect Text to VEC A and Shape or SVG to VEC B. Toggle layer buttons or patch rhythmic gates into GATE A–D, then map Layer on Vector Transform or Vector Style to animate each branch independently.'],
   VectorSelect:['Compute per-object selection weights (0 to 1) so downstream Vector Transform and Vector Style affect targeted subsets.','Insert Vector Select between Array and Vector Style. Switch Mode to Step (Stride 2) to color every second object, or switch to Mask and patch a Noise or Distance Field video into MASK to drive selection spatially.'],
   VectorTransform:['Move a whole scene or vary each object independently.','Use Triangle and an 8 × 8 grid. Select ATTR, click the source under Rotate and choose Index. Raise its outer ring to +75%. The triangles turn progressively across the grid. Switch to CV. The image stays the same.'],
   VectorStyle:['Set per-object fill color, opacity and stroke width/cap/join using CV and scene attributes.','Place Vector Style before Vector Render. Switch to ATTR, map Index to Hue (+100%) to spread a rainbow across an Array or Text, then switch Paint target to Outline and adjust Stroke width to draw crisp vector outlines.'],
   VectorRender:['Rasterize a vector scene into RGBA video, coverage mask, native object ID (rescaled to (i + 1) / N across the scene) and signed distance field passes.','Connect VIDEO to Monitor to inspect multi-color fills and strokes. Switch Monitor to ID to see distinct grayscale per-object IDs (ideal for Time Field or Color Ramp), or patch DIST into Relief or Color Ramp for smooth vector SDF effects.']
  }[k]
  document.title=streams[k].name+' · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>${streams[k].name}</h1>
   <p class="lead">${lead}</p><template data-panel></template>
   ${k==='Ascend'?'<h2>Eight styles</h2><p>These frames show the same 16 voices with Trace enabled and a different Bend phase on each channel. Start with Classic and set Bend to zero for straight piano bars.</p>'+visualGrid(streams[k].examples.map(([name,src])=>({name,src}))):''}
   ${k==='VectorShape'?shapeGuide():''}
   ${k==='VectorShape'?'<p><strong>Patches saved in 2.1.3.</strong> The original Influence settings still apply. With Circle, Rectangle or Triangle selected, Shape CV stays within those three shapes. Select Polygon or a later shape to use the full CV range. Newly added modules use all ten shapes from the start.</p>':''}
   ${k==='VectorRender'?'<p><strong>Patches saved in 2.1.3.</strong> Existing modules keep their 12 HP width, VEC connection and RGBA Influence settings. Look for ID and DIST above VIDEO and MASK. New instances use the 16 HP layout shown here. Saving and reopening the patch keeps each layout.</p>':''}
   ${SCManual.settingsRow([
     ...(k==='VectorMerge' ? [] : [[k==='TextCue'?'OFFSET CV':'CV beside knobs','−10 to +10 V']]),
     ['1 scene unit','Half the picture height']
   ])}
   <h2>Try it in Rack</h2><p>${k==='TextCue'?'Dock <a href="#TextCue">Text Cue</a> directly to the left of <a href="#VectorText">Text</a> so the matching seam LEDs line up. Connect Text’s VEC output to <a href="#VectorRender">Vector Render</a>.':k==='VectorMerge'?'Connect two sources to VEC A and B on Vector Merge, then VEC OUT to <a href="#VectorRender">Vector Render</a>.':k==='Ascend'?'Patch IMAGE directly to <a href="#Monitor">Monitor</a>. To process the note shapes separately, connect VEC to <a href="#VectorRender">Vector Render</a>.':k==='VectorShape'||k==='VectorText'||k==='VectorSvg'?'Connect this module’s VEC output to <a href="#VectorRender">Vector Render</a>. Insert <a href="#VectorTransform">Vector Transform</a> or <a href="#VectorStyle">Vector Style</a> when you want independent object edits.':k==='VectorRender'?'Connect <a href="#VectorShape">Shape</a> through <a href="#VectorArray">Array</a> to VEC IN.':'Connect <a href="#VectorShape">Shape</a> to VEC IN'+(k==='VectorArray'?'':' through <a href="#VectorArray">Array</a>')+', then VEC OUT to <a href="#VectorRender">Vector Render</a>.'} Connect Vector Render VIDEO to <a href="#Monitor">Monitor</a>.</p>
   <p>${exercise}</p>
   ${k==='VectorShape'?'<h2>Ten procedural shapes</h2><p>Circle, Rectangle and Triangle are joined by Polygon, Star, Ring, Rounded Rectangle, Line, Arc and Cross. Sides controls Polygon vertices and Star points (3–24). Detail adjusts the inner radius, hole size, corner radius, arm width, arc sweep or line thickness depending on the shape. Line and Arc render with a default stroke.</p>':''}
   ${k==='VectorRender'?'<h2>Four render outputs</h2><ul><li><strong>VIDEO</strong> is the full RGBA image with fills, strokes and transparency.</li><li><strong>MASK</strong> is coverage (black outside, white opaque, gray partial coverage).</li><li><strong>ID</strong> is an unblurred grayscale object identifier. Background is zero.</li><li><strong>DIST</strong> is a signed distance field. The contour is 0.5, inside is lower and outside is higher. Set Dist range in pixels. Connect DIST to <a href="#SdfBoolean">SDF Boolean</a> to combine vector shapes with other distance fields.</li></ul><p>Hover over any connected VEC input or output with Rack tooltips enabled to view a miniature of the scene and its object count, even before rasterization.</p>':''}
   ${k==='TextCue'?'<h2>Timed and triggered text</h2><p>Sync follows project time and uses OFFSET to shift cues by up to ten seconds. LRC timestamps identify lyric starts and SRT cues include start and end times. Plain text uses Trigger mode. NEXT and PREV wrap around the cue list, and RST returns to the first cue. TRIG emits a 10 ms pulse at each change, PROG tracks timed cue progress from 0 to 10 V, and ACTV is high while a nonempty cue is active. The cue data is included in the saved patch.</p>':''}
   ${k==='VectorSvg'?'<h2>Artwork and pivots</h2><p>Use Per Shape to keep individual paints and centers, or Combined to transform all contours as a single object with a common paint and fill rule. Filled SVG paths close implicitly while their strokes retain open ends. White paint preserves opacity and gradient stop alpha. SVG supports solid paint, linear and centered radial gradients within NanoSVG’s path-based SVG subset.</p><h2>Morphing keyframes</h2><p>Load matching shapes and contours from a target file or an ordered folder. Align path winding and start points. The source remains visible if a target is invalid. The circular-arrow button reloads the source and current target or folder during the session. Saved patches carry the embedded artwork. The three-dot menu can open the source folder or drop the file links while keeping the artwork.</p>':''}
   ${k==='VectorText'?'<h2>Moving a patch</h2><p>The bundled Oxanium faces travel with the plugin. To share another typeface, make the identical font file available on both systems if its license allows it. Put it in Fonts inside the current Format Master project folder or select Add font file on each computer. The browser remembers local paths and favorites on this computer only. A missing character may display a placeholder. Use a font with outlines covering the required writing systems.</p>':''}
   `
  return
 }
 if(k==='Islands'){
  const m=streams[k]
  document.title='Islands · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>Islands</h1>
  <p class="lead">Turn a mask into separate regions. Give each one a color, a delay or its own coordinate system. All eight outputs share one analysis of the current frame.</p>
  <template data-panel></template>
  <h2>Find the islands</h2>
  <p>Patch <a href="#ReactionDiffusion">Reaction Diffusion</a> OUT to MASK and COLOR to <a href="#Monitor">Monitor</a>. Start with THRESHOLD at 50%, MIN AREA at 4 and TRACK on. Raise THRESHOLD until neighboring shapes separate. Watch the region counter and compare COLOR with EDGE. Each knob has a CV input beside it. Drag the center for the base value and the ring for signed Influence.</p>
  <h2>Give each region its own delay</h2>
  <p>Connect an animated <a href="#Pattern">Pattern</a> to <a href="#TimeField">Time Field</a> IN and Islands RAND to its MAP. Set HISTORY to 32 frames, TIME to zero and DEPTH to +100%. Send Time Field OUT to Monitor and allow the history to fill. The moving picture should now jump between different moments at the island boundaries. Change SEED to redistribute those delays.</p>
  ${tidalMemory()}
  <h2>Eight maps from one frame</h2>
  <p>Each output uses opaque black outside the selected regions. All maps use 16-bit normalized channels at canvas resolution. Analysis runs on a smaller grid when ROWS or the width limit requires it. For these examples, SPREAD is 180° and SIZE GAIN is 75×.</p>
  ${visualGrid(m.examples.map(([name,src])=>({name,src})))}
  <h2>How tracking works</h2>
  <p>TRACK compares the last two analyzed masks. The largest shared area gets first choice, and an ID can be assigned only once. When a region splits, the part with the greatest overlap keeps its ID. On a merge, the old region contributing the most cells usually wins. Equal overlaps use scan order and then the lower internal ID. A region that moves without any overlap gets a new ID.</p>
  <p>Tracking starts fresh when loading a patch, changing grid dimensions or resetting. Bypass passes MASK through and clears tracking when rendered. The display reports the last requested frame. Analysis reads the thresholded grid back to the CPU. Lower ROWS if large masks slow down playback.</p>`
  return
 }
 if(k==='Relief'){
  const m=streams[k]
  document.title='Relief · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>Relief</h1>
  <p class="lead">Light a moving height map or an RGB normal map. Follow the red point on the compass as you move the light. The surface stays in place while the highlights travel.</p>
  <template data-panel></template>
  ${tidalMemory()}
  ${moltenTide()}
  <h2>Light a growing surface</h2>
  <p>Patch <a href="#ReactionDiffusion">Reaction Diffusion</a> OUT to HGT and Relief OUT to <a href="#Monitor">Monitor</a>. Leave NORM open. Set HEIGHT to 18 and sweep AZIMUTH from 0° to 180°. Look for highlights moving to the opposite side of the ridges. Turn HEIGHT below zero to make the ridges look engraved.</p>
  <p>For color, split the same growth signal through <a href="#ColorRamp">Color Ramp</a> into COLOR. Patch <a href="#Noise">Noise</a> into RGH and compare SPEC with OUT. Drag the center of each knob for its base value and the ring for signed CV Influence. Try a slow LFO on AZIMUTH or a kick envelope on HEIGHT with Add to knob enabled.</p>
  <h2>Compare the five outputs</h2>
  ${visualGrid(m.examples.map(([name,src])=>({name,src})))}
  <p>For a second light, connect NORM to NORM on another Relief. Use the same COLOR source and change the second azimuth. You can also feed <a href="#DistanceField3D">Distance Field 3D</a> NORM into Relief. Those normals use world axes. HGT and HEIGHT are inactive whenever NORM is connected.</p>
  <p>Bypass passes COLOR through, falling back to HGT. Without either input, bypass has no picture. Relief shades a surface without displacing pixels or casting shadows.</p>`
  return
 }
 if(k==='ReactionDiffusion'||k==='FlowField'){
  const reaction=k==='ReactionDiffusion',m=streams[k]
  document.title=m.name+' · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>${m.name}</h1>
  <p class="lead">${reaction?'Grow a living pattern from a few spots or a video mask. Two simulated chemicals spread and react on a grid.':'Create a direction and strength at every pixel. Generate a field from scratch or follow the contours of a picture.'}</p>
  <template data-panel></template>
  ${reaction?`<h2>Grow a labyrinth</h2>
  <p>Patch OUT to <a href="#Monitor">Monitor</a>. Choose Labyrinth from LOOKS and watch the spots stretch into branching paths over several seconds. Click HOLD, press INJECT and release HOLD. The new spots grow into the old pattern. Compare EDGE with OUT.</p>
  <p>Connect <a href="#FlowField">Flow Field</a> FLOW to FLOW. Choose Vortex, then move DRIFT slowly through zero to reverse the current. For rhythmic growth, patch a kick trigger into the jack beside INJECT. Connect <a href="#Key">Key</a> to INK to stamp a shape on each hit.</p>
  <h2>Compare seven starting points</h2><p>LOOKS changes FEED, KILL and both diffusion rates, then reseeds. These examples use the internal seeds and no flow. A patch stores the controls. To reproduce a starting frame, send RESET at the start of playback. The simulation runs when a downstream module requests frames. After a long gap it advances at most a quarter second per frame.</p>`:
  `<h2>Turn a grid into a vortex</h2>
  <p>Connect FLOW to FLOW on <a href="#TileSampler">Tile Sampler</a> and its OUT to <a href="#Monitor">Monitor</a>. Leave SRC open to use the wedges. Choose Vortex and set RATE to 0.1 Hz. The entire field turns once every ten seconds. Set RATE back to zero and pulse RST.</p>
  <p>For quarter turns, disconnect FLOW. Patch ANGLE through <a href="#VideoQuantizer">Video Quantizer</a> with four steps and route LOW to ROT. Set TURN to 360° and ANGLE to 0° on Tile Sampler. Use MAG to control SCL if you want to hide stationary cells.</p>
  <h2>Trace a growing image</h2><p>Restore the direct FLOW cable and unplug ROT. Patch <a href="#ReactionDiffusion">Reaction Diffusion</a> OUT to IN and choose Contour. Wedges now follow the edges of the growing pattern. This mode reads brightness differences within one frame. It does not estimate motion between frames. Use a second Flow Field for advection to avoid a cable loop.</p>`}
  ${reaction?tidalMemory()+moltenTide():''}
  ${cellularCurrent()}
  ${visualGrid(m.examples.map(([name,src])=>({name,src})))}`
  return
 }
 if(k==='TileSampler'||k==='VideoQuantizer'){
  const tile=k==='TileSampler'
  document.title=streams[k].name+' · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))}</div><h1>${streams[k].name}</h1>
  <p class="lead">${tile?'Build a grid of video copies. Six maps control the appearance and position-independent orientation of each copy.':'Turn smooth changes into distinct levels. Process an RGB picture, brightness or one channel and choose the output range you need.'}</p>
  <template data-panel></template>
  ${tile?`<h2>Try quarter turns</h2><p>Leave SRC and FLOW open. Connect grayscale <a href="#Noise">Noise</a> to <a href="#VideoQuantizer">Video Quantizer</a> IN. Set STEPS to 4, patch LOW to ROT and connect OUT to <a href="#Monitor">Monitor</a>. At ANGLE 0° and TURN 360°, the wedges point right, up, left or down. Increase GAIN on the quantizer if only two directions appear.</p>
  <p>Patch HIGH to SCL and set SCALE to 100%. The wedges now have four sizes.</p>`:
  `<h2>Try a moving threshold</h2><p>Patch <a href="#Media">Media</a> or <a href="#Noise">Noise</a> into IN. Select LUMA, set STEPS to 2 and connect FULL to <a href="#Monitor">Monitor</a>. Move OFFSET to grow and shrink the white areas. Raise STEPS to 4 and compare LOW, HIGH and FULL. Only FULL contains both black and white when the source spans the entire range.</p>
  <p>For the next experiment, follow the <a href="#TileSampler">Tile Sampler exercise</a> to connect LOW to ROT and HIGH to SCL.</p>`}
  ${quarterTurn()}`
  return
 }
 if(k==='Plate'){
  document.title='Plate 8P · Signal Cult Video'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))} · 8 HP</div><h1>Plate 8P</h1>
  <p class="lead">Label a row and monitor its video. Switch formats to see how Plate fits the picture and turns the row name.</p>
  <div class="quicklinks plate-formats"><span id="plate-format" aria-live="polite"></span><button type="button" id="plate-play"></button></div>
  <template data-panel></template>
  <h2>Try a portrait frame</h2><p>Connect <a href="#Pattern">Pattern</a> OUT to IN and name the row RINGS. Switch Pattern from 1280 × 720 to 720 × 1280 without a Format Master override. The preview grows taller and RINGS turns horizontal. Unplug IN to expand the label.</p>
  <h2>Organize a row</h2><p>Right-click and choose Select row to select this Plate and the modules to its right up to the next Plate. <b>Jump to</b> lists Plate 2P, Plate 4P and Plate 8P in rack order. Choose <b>Accent</b> to set the color of both bars. Dim the rack to see them glow above and below the name, even with the preview on. Save the patch to keep the name, accent, size and preview setting.</p>`
  return
 }
 if(k==='Splice'){
  document.title='Theia Bridge · Signal Cult'
  view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))} · Windows</div><h1>Theia Bridge</h1>
  <div class="note"><h3>Experimental · Save a copy first</h3><p>This bridge relies on the way Theia and NanoVG draw images. A Rack or Theia update can freeze the picture, show a black frame or crash Rack. Tested with the unmodified VCV Library builds of Theia 2.0.0 and 2.1.0 and Rack 2.6.6 on Windows x64.</p></div>
  <h2>Live preview only</h2>
  <p><a href="#Recorder">Recorder</a> cannot capture or render video from Theia Bridge, even through an effect or mixer. A saved take cannot recreate the live Theia picture. To <a href="#mp4">export a video</a>, connect a Signal Cult video source directly to Recorder, leave the bridge out of that signal path and record a new take.</p>
  <template data-panel></template>
  <p class="quicklinks"><a href="#theia">Record a Theia patch live in OBS Studio via Spout ↗</a></p>
  <h2>One bridge, two directions</h2><p>Place Theia Output on the left, the 14 HP Bridge in the middle and an empty Theia Source on the right. Keep them in one row with at most 1 HP between neighbors. Each direction also works alone.</p>
  <p><b>VIDEO IN → Source</b> sends live RGB at 1280 × 720. LIVE means the bridge is updating Source. A file you selected takes priority. Choose Clear in the Source menu to resume.</p>
  <p><b>Output → VIDEO OUT</b> returns the Theia picture to Signal Cult. LINKED means the bridge found Output. Use the VIDEO OUT jack on the bridge. Patch VIDEO OUT to <a href="#VideoSend">Video Send</a> to share the picture over Spout.</p>
  <h3>Checking a connection</h3>
  <p>The bridge tries each direction independently, including on untested versions. NO SOURCE or NO OUTPUT means the matching neighbor is missing or unavailable. Check the row and spacing first.</p>
  <p>NO PATH means the bridge cannot identify the Source file setting. LOAD FAILED or NO TEXTURE means it could not access the live image. NO IMAGE means the bridge found Output but could not read its display. Check that Output shows a picture and VIDEO OUT feeds an active receiver. If the problem persists, try a tested version.</p>
  <p>There is no alpha channel or guaranteed frame lock. Disconnecting can leave the last frame visible. Source can save an absolute path to the SC-Live.png placeholder. After moving a patch, clear Source if it reports SOURCE BUSY.</p>
  <h2>Tape Loop</h2><p>Flashing images. Turn down the volume first. Choose your device in Audio 2. RUN starts the score at 92 BPM. To restart, switch RUN off and tap RST. Change Pulse rings to Grid and turn ZOOM on Live input. Contrast processes blue, B R G reorders the channels and Trails adds feedback. Turn MIX down to see the direct return.</p>
  <p>Shift+1 · Result and RUN/RST<br>Shift+5 · Pulse rings<br>Shift+6 · Two-way (Bridge)<br>Shift+7 · Pulse score</p>
  <p>Install <a href="https://library.vcvrack.com/Theia/Image">Source</a>, <a href="https://library.vcvrack.com/Theia/Proc">Proc</a>, <a href="https://library.vcvrack.com/Theia/Color">Color</a> and <a href="https://library.vcvrack.com/Theia/Output">Output</a> from Theia. Also required are <a href="https://docs.signal-cult.works/">Signal Cult Audio (Drift)</a>, <a href="https://library.vcvrack.com/Fundamental/VCO">VCO</a>, <a href="https://library.vcvrack.com/Fundamental/ADSR">ADSR</a>, <a href="https://library.vcvrack.com/Fundamental/VCA-1">VCA</a>, <a href="https://library.vcvrack.com/Fundamental/Pulses">Pulses</a>, <a href="https://library.vcvrack.com/Core/AudioInterface2">Audio 2</a>, <a href="https://library.vcvrack.com/MindMeldModular/PatchMaster">PatchMaster</a>, <a href="https://library.vcvrack.com/Stoermelder-P1/Glue">GLUE</a>, <a href="https://library.vcvrack.com/Stoermelder-P1/Goto">GOTO</a> and <a href="https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey">Inklen Cable Colour Key</a>.</p>
  <a class="cta" download="Tape Loop.vcv" href="data:application/json;base64,@@TAPE@@">Download Tape Loop ↓</a>`
  return
 }
 const send=k==='VideoSend'
 document.title=streams[k].name+' · Signal Cult'
 view.innerHTML=`<div class="eyebrow">${chapterHeading(keys.indexOf(k))} · Live video</div><h1>${streams[k].name}</h1>
 <p class="lead">${send?'Share a live picture with other applications via Spout, Syphon or PipeWire on this computer.':'Use a live Spout, Syphon or PipeWire sender as a video source in Rack.'}</p>
 <p>For platform requirements or a red stop sign, open Video sharing below.</p>
 <template data-panel></template>
 ${send?`<h2>Publish a picture</h2><ol><li>Patch the video output of <a href="#Pattern">Pattern</a> or your final effect into IN.</li><li>Click the sender name, type a unique name and press Enter.</li><li>Select the name shown under Sending in your receiving application. The stream uses the input resolution and continues when the module scrolls out of view. Bypass or unplug IN to stop sharing.</li></ol>`:
 `<h2>Choose a source</h2><ol><li>Start a Spout, Syphon or PipeWire sender on this computer.</li><li>Click Active sender and select a name to keep the connection tied to that source. Rack saves your choice. If the sender exits, the module waits for it to return.</li><li>Patch OUT to <a href="#Monitor">Monitor</a> or a video effect. The received resolution follows the sender.</li></ol>`}



 <p class="quicklinks"><a href="#theia">Using Spout with Theia ↗</a></p>`
}
function download(k){
 if(k==='Scan')SCManual.download('VEC and DIST - Scan.vcv',streams.Scan.patch)
 else if(k==='AS-01')SCManual.download('Petal Voice - AS-01.vcv',streams[k].patch)
 else if(k==='VectorMotion')SCManual.download('Petal Voice - Vector Motion.vcv',streams[k].patch)
 else if(k==='SdfToVec')SCManual.download('Five Islands - Morph All.vcv',streams[k].patch)
 else if(k==='DrumKit')SCManual.download('Drum Visuals-Audio.vcv',Uint8Array.from(atob(scope.archive),c=>c.charCodeAt(0)))
 else SCManual.download('Signal Cult - '+db[k].name+'.vcv',db[k].patch)
}
let current
db.BlendPlus.gallery=db.Blend.gallery
const lessons=@@WORKSHOP@@
function tutorial(id){
 const t=tutorials[id],k=t.key,m=db[k],drums=id==='drum-visuals',patch=lessonPatch(id)
 const images={...tutorialImages,upper:m.gallery?.[1]?.images[0],lower:m.gallery?.[3]?.images[0]}
 document.title=t.title+' · Signal Cult'
 view.innerHTML=`<div class="eyebrow">Tutorials · ${lessonIds.indexOf(id)+1} / ${lessonIds.length}</div>
 <div class="row"><h1>${E(t.title)}</h1><button class="cta" onclick="download('${drums?'DrumKit':k}')">Download ${drums?'Drum Visuals with audio':E(m.name)} patch ↓</button></div>
 <p class="lead">${E(t.lead)}</p>${libraryLinks(patch)}
 ${drums?'<div class="sc-grid scopeGrid">'+scopeCard('Kit','Drums · audio','Play one clip at a time. Both use the same mix.')+scopeCard('BloomKit','Distance Field × Noise','The same three envelopes drive size, twist and noise.')+'</div>':k==='VectorScope'?scopeGallery(false):motion(k,m)+converterViews(k)}
 ${t.stages.length?`<h2>Follow the signal</h2>
 <div class="steps">${t.stages.map(([image,caption])=>`<figure><img src="${m[image]||images[image]}" alt="${E(caption)}"><figcaption>${E(caption)}</figcaption></figure>`).join('')}</div>`:''}
 ${m.wiring?'<figure><img loading="lazy" src="'+m.wiring+'" alt="Time Field patch with two rows feeding Blend"></figure>':''}
 <h2>Try it in Rack</h2>
 <div class="twos">${t.steps.map(([title,copy],i)=>`<div class="note"><h3>${no(i)} · ${E(title)}</h3><p>${E(copy)}</p>${id==='echoes'&&i===3?'<figure><img src="'+images.mushroom+'" alt="Mushroom mask"><figcaption>KEY · white admits feedback</figcaption></figure>':''}</div>`).join('')}</div>
 <div class="issue"><b>Check your patch</b>${E(t.tip)}</div>
 <details><summary>Patch by cable · ${patch.cables.length} connections</summary>${route({patch},k)}</details>
 <p><a class="accent" href="#${k}">Explore the ${E(m.name)} panel and controls ↗</a></p>`
}
function chapter(film,time,content,card=false){
 const style=card?' class="card" style="text-align:left"':''
 if(film.trailer)return `<a${style} href="https://youtu.be/${film.youtube}?t=${Math.floor(time)}" target="_blank" rel="noopener" onclick="this.closest('main')?.querySelector('video')?.pause()">${content}</a>`
 return `<button${style} onclick="seekScore(${time})">${content}</button>`
}
function performancePlayer(film,poster,title,duration){
 const hosted=!film.trailer && ['http:','https:'].includes(location.protocol)
 return `<figure class="motion">
 <video id="scorePlayer" controls playsinline preload="metadata" poster="${film.parts[poster]}" aria-label="${E(title)} music video">
 <source src="${film.clip}" type="video/webm">
 </video>
 <figcaption>${E(title)} · ${film.trailer?`${film.trailer} s trailer · full video ${duration}`:duration} · 24 fps · stereo. Recorded directly from the Rack patch.<br>Music and recording © 2026 Signal Cult. See Credits &amp; licenses for music permissions.</figcaption>
 <div class="quicklinks">
 <a id="watchScore" data-film="${film.youtube}" href="https://youtu.be/${film.youtube}" target="_blank" rel="noopener" onclick="document.querySelector('#scorePlayer')?.pause()">Watch on YouTube ↗</a>
 ${hosted?'<button id="switchScore" onclick="switchScore()">Use YouTube player</button>':''}
 </div></figure>`
}
@@YOUTUBE_JS@@
function switchScore(){
 const video=$('#scorePlayer'), frame=$('#youtubeScore'), toggle=$('#switchScore')
 if(frame){
  frame.remove()
  video.style.display=''
  toggle.textContent='Use YouTube player'
  return
 }
 video.pause()
 const consent=document.createElement('dialog')
 consent.setAttribute('aria-labelledby','youtubeTitle')
 consent.style.width='min(92vw, 34rem)'
 consent.innerHTML='<h2 id="youtubeTitle">Load YouTube?</h2><div></div>'
 youtubePermission(consent.querySelector('div'),{
  privacy:@@YOUTUBE_PRIVACY@@,
  explanation:'Choose Cancel to keep the local player. To withdraw consent, choose Use local player.',
  allow:()=>consent.close('allow'), cancel:()=>consent.close()
 })
 consent.querySelector('#decline').autofocus=true
 toggle.closest('figure').append(consent)
 consent.addEventListener('close',()=>{
  consent.remove()
  if(consent.returnValue==='allow' && video.isConnected) loadScorePlayer(video,toggle)
 },{once:true})
 consent.showModal()
}
function loadScorePlayer(video,toggle){
 const embed=youtubeFrame(video.getAttribute('aria-label'))
 embed.id='youtubeScore'
 video.style.display='none'
 video.after(embed)
 toggle.textContent='Use local player'
 seekScore(video.currentTime)
}
function seekScore(time){
 const player=$('#scorePlayer'), link=$('#watchScore'), embed=$('#youtubeScore')
 const seconds=Math.floor(time)
 link.href='https://youtu.be/'+link.dataset.film+(seconds?'?t='+seconds:'')
 link.textContent=seconds?'Watch on YouTube at '+Math.floor(seconds/60)+':'+String(seconds%60).padStart(2,'0')+' ↗':'Watch on YouTube ↗'
 player.currentTime=time
 if(embed)embed.src=youtubeSource(link.dataset.film,seconds)
 else player.play().catch(()=>{})
 ;(embed||player).scrollIntoView({block:'center'})
}
function performanceNavigation({patch}){
 const find=model=>patch.modules.find(m=>m.model===model).data
 const names=new Map(find('Glue').labels.map(l=>[l.moduleId,l.text]))
 names.set(patch.modules.find(m=>m.model==='Monitor').id,'Monitor & RUN')
 const jumps=find('Goto').jumpPoints.map((point,i)=>`<div><kbd>Shift + ${(i+1)%10}</kbd> · ${names.get(point.moduleId)}</div>`)
 return `<h2>Play the patch</h2>
 <p>Install Signal Cult Video, Drift and the modules linked below. MindMeld PatchMaster controls playback. Stoermelder PackOne supplies GLUE for labels and GOTO for navigation. Audio 2 opens without a selected device. Select your own stereo output and start at low volume.</p>
 <p>Move the pointer over the rack and press <b>Shift + 1</b>. Tap RST below RUN to cue the first bar. Press RUN once to start Melody, Drums and Visual score together. Press it again to stop. The shortcuts move your view without changing the music.</p>
 <div class="twos jump-map"><div class="note"><h3>Transport & rhythm</h3>${jumps.slice(0,5).join('')}</div><div class="note"><h3>Picture</h3>${jumps.slice(5).join('')}</div></div>
 <p>Peach labels mark the instruments and audio mix. Yellow marks the reset button, visual sequencer and envelopes. Cyan marks the image layers and effects.</p>`
}
function recordPerformance(){
 return `<h2>Record your performance</h2>
 <p>Find <a href="#Recorder">Recorder</a> beside Monitor. Both receive the final Blend output. The stereo mix also feeds Audio 2 directly. Channels 1 and 2 of VCV 8vert lower the recording level before L / MONO and R. Adjust them together to preserve the stereo balance.</p>
 <p>Format Master sets 1920 × 1080 at 24 fps. With RUN off, tap RST. Check for a green project LED in Format Master, press REC / STOP, then press RUN. At the end, press REC / STOP again, stop RUN and tap RST. In Format Master choose MP4 with HEVC NVENC and Save and render before recording. If your GPU lacks a compatible encoder, choose HEVC (CPU) or MKV with FFV1.</p>`
}
const audioProject="https://github.com/rewired/signal-cult-rack/tree/main/audio"
const driftRequirement=`<div class="quicklinks">
<b>Required for the patch</b>
<a href="${audioProject}" target="_blank" rel="noopener">Signal Cult Audio · Drift ↗</a>
<a href="https://github.com/rewired/signal-cult-rack/releases/latest" target="_blank" rel="noopener">Download Drift ↗</a>
</div>`
function druckkammer(){
 const beat=60/130,bar=beat*4
 const scenes=[
 ['Intro','The red cap grows against four rotating paths. Watch the white spots when the offbeat hats start.'],
 ['Groove','The mushroom steps sideways. Each kick opens the two sector blades.'],
 ['Build','Twelve mushrooms fill the screen. Every fourth bar cuts back to one.'],
 ['Pressure','The blades turn as the mushroom shifts across them. Watch the background twist against the steady kick.'],
 ['Break','The blades retreat. The cap grows through a longer trail. Watch its edges during the snare roll.'],
 ['Drop','The large cap and the jaws return. The low tom scatters the small mushrooms in bars 88 and 96.'],
 ['Peak','The grid alternates with the solo mushroom. The ride brightens the foreground on three beats out of four.'],
 ['Exit','The grid dissolves into a shrinking cap. The hats keep the spots moving after the kick stops.']]
 const clock=t=>Math.floor(t/60)+':'+String(Math.floor(t%60)).padStart(2,'0')
 document.title='Druckkammer · Signal Cult'
 view.innerHTML=`<div class="eyebrow">Tutorials · Druckkammer · 130 BPM · 128 bars</div>
 <div class="row"><h1>Make mushrooms dance</h1><a class="cta" download="Druckkammer.vcv" id="scoreDownload">Download the full Rack patch ↓</a></div>
 ${driftRequirement}
 <p class="lead">Build a fly agaric from distance fields and play its white spots with a hi-hat. The Brandenburg Gate lights up behind the cap as two rotating sectors snap to the kick. A third Drift cuts between a single sprite and a grid of twelve.</p>
 <div class="issue"><b>Before you press Play</b>This video contains rhythmic flicker, moving geometric patterns and quick cuts. Playback starts only when you press Play or choose a scene.</div>
 ${performancePlayer(pressure,1,'Druckkammer','3:56')}
 <div class="quicklinks">${[[4,'First hats'],[16,'Watch the spots'],[78,'Snare roll'],[80,'Drop'],[96,'Peak']].map(([n,name])=>chapter(pressure,n*bar,`${name} ↗`)).join('')}</div>
 <h2>Follow the eight scenes</h2><p>${pressure.trailer?'Scene cards and cue links open the full video on YouTube at that point. The trailer and stills work offline':'Select a frame to play its section'}. At 130 BPM each group of 16 bars lasts just under 30 seconds. Use the clock from the music to keep the picture in time.</p>
 <div class="tiles">${scenes.map(([name,copy],i)=>chapter(pressure,bar*i*16,`<img src="${pressure.parts[i]}" alt=""><div><span class="eyebrow">${clock(i*16*bar)} · Bars ${16*i+1}–${16*i+16}</span><h3>${name}</h3><p>${copy}</p></div>`,true)).join('')}</div>
 ${performanceNavigation(pressure)}
 ${libraryLinks(pressure.patch)}
 ${recordPerformance()}
 <h2>Build the mushroom</h2>
 <div class="twos">${[
 ['Cut the cap','Press Shift + 6 to find Cap. Set shape A to Sector at 64% size and an angle close to 180°. Send DIST to Color Ramp. Put orange inside the contour and deep red at its edge. Keep KEY free for the mask.'],
 ['Add the stem','Just below Cap, use Stem with Trapezoid rotated 180°. Unlink the axes. Try 27% across and 51% high. Map KEY to warm cream, then lay the red cap over the stem using the cap KEY as the Blend mask.'],
 ['Play the spots','Select Blob in Spot shape below Stem. Feed KEY to Spots (Shift + 7). Set 128 copies, 13 columns, 8.2% scatter, 85% size and 39% size variation. Seed 29 keeps the same freckles from beat to beat. Try a different seed to move them.'],
 ['Tint and pulse','Patch the red ramp to Blend A, an ivory Color Source to B and the scattered spots to MASK. The next Blend clips the cap to its silhouette. Send GATE 3 from Drums through Hat env to A SIZE XY on the Blob. Ctrl + right-click the knob and set direct 0–10 V, 17% depth and −19.5% offset.'],
 ['Snap the jaws','Press Shift + 8 for Jaws. Set both shapes to Sector. Turn them +90° and −90°, separate them horizontally and choose Union. Send Kick env to both ANGLE inputs. They sweep from about 74° to 144°. Rotate the combined field with Visual score track 4.'],
 ['Cut to the grid','Split the pixelated picture into two paths. Transform moves a single sprite. Grid (Shift + 0) makes twelve copies in four columns. On each path, patch R, G and B from Split to Join and leave alpha open. This fills transparent regions with opaque black before the cut.']
 ].map(([name,body],i)=>`<div class="note"><h3>${no(i)} · ${name}</h3><p>${body}</p></div>`).join('')}</div>
 <h2>Put the Brandenburg Gate behind the cap</h2>
 <p>Press Shift + 9 for Gate. Watch scene 04. Follow the cyan outline up from the six columns to the four horses on the roof. To inspect the silhouette alone, connect KEY from Gate to a second Monitor.</p>
 <div class="twos">
 <div class="note"><h3>01 · Open five passages</h3><p>In Shafts and Bases, unlink X and Y on the Square shapes. Stretch one into a shaft and a second into its capital. Set REPEAT X to 8. Repeat the two blocks of the base at the same spacing. Union their DIST outputs, then intersect the row with a centered box to keep the middle six columns.</p></div>
 <div class="note"><h3>02 · Stack the roof</h3><p>Facade combines the cropped columns with the roof and steps. Set B to Intersection and C and D to Union. Narrow the raised center block in Roof to see where the Quadriga sits.</p></div>
 <div class="note"><h3>03 · Suggest the Quadriga</h3><p>The bottom two rows pair four elongated circles with smaller heads. The two outer horses lean away from the central standard. Follow DIST into Quadriga and Gate. Disconnect the standard and the heads to see how little detail is needed at this scale.</p></div>
 <div class="note"><h3>04 · Light the facade</h3><p>Run the final DIST through Color Ramp. Put pale turquoise near 50% to trace the edges and dark blue inside. Feed KEY to the Blend mask. Visual score track 3 raises the Screen mix as the sectors grow. Compare the bright gate in scene 04 with the dark break in scene 05.</p></div>
 </div>
 <h2>Patch the six drum gates</h2><p>Read the ADSRs from left to right beside Visual score (Shift + 5). Change one release at a time. The music keeps playing when you disconnect a visual envelope.</p>
 ${[['Kick','Both sector angles'],['Snare','Pixelate · block width'],['Offbeat hat','White spots · blob size'],['Metal','Background · twist'],['Low tom','Scatter · grid to random'],['Noise ride','Last Screen blend · mix']].map(([name,target],i)=>`<div class="cable"><strong>Gate ${i+1} · ${name}</strong><span>→</span><span>${target}</span></div>`).join('')}
 <h2>Write your own cuts</h2><p>Visual score runs eight 64-step scenes at ×1. One step lasts one beat. Edit velocity on an active step to change its 0–10 V output. Tracks 1–4 control mushroom zoom, horizontal travel, jaw scale with gate lighting and jaw rotation. Tracks 5–8 control the grid cut, polar repeats, background brightness and feedback.</p>
 <div class="issue"><b>Try a one-bar cut</b>In scene 03 set track 5 velocities to 1% for steps 1–4 and 98% for steps 5–8. The first bar shows a single mushroom. The next bar fills the screen. For less flicker, lower the depth of the final Screen mix and the Pixelate width.</div>
 <p class="quicklinks">${['DistanceField','SdfBoolean','ColorRamp','Blend','Pixelate','Transform','Scatter','Feedback'].map(k=>`<a href="#${k}">${db[k].name} ↗</a>`).join('')}</p>`
 $('#scoreDownload').href='data:application/octet-stream;charset=utf-8,'+encodeURIComponent(rackJSON(pressure.patch))
}
function vespers(){
 const scenes=[
 ['Intro','The ring starts nearly closed. Watch for the first bass note and kick in bar 5.'],
 ['Verse','Five petals emerge. The snare twists the center on beat three.'],
 ['Build','Watch the image fold into a kaleidoscope and open again. Short chord pulses rotate the folds.'],
 ['Chorus','Eight petals pulse on all four beats. Listen for the bass half a beat later and watch its ripple travel across the rings.'],
 ['Break','The kick drops out. Three small circles recede while the feedback trails linger.'],
 ['Return','The bass moves alone for two bars. The center pulses again when the kit returns.'],
 ['Finale','The lead draws a widening trace across nine satellites. Follow the cuts back to the flower and the two-beat drum rest in bar 56.'],
 ['Outro','The outer rings shrink. The last kick and low D land together in bar 63.']]
 document.title='Blacker Vespers · Signal Cult'
 view.innerHTML=`<div class="eyebrow">Tutorials · Blacker Vespers · 64 BPM · 64 bars</div>
 <div class="row"><h1>Sequence a music video</h1><a class="cta" download="Blacker Vespers.vcv" href="#" id="scoreDownload">Download the full Rack patch ↓</a></div>
 ${driftRequirement}
 <p class="lead">Play the palette with the chords. The two pad voices color the background and rings, the bass sends ripples across the frame and the lead draws a moving line. A third Drift switches the entire composition between two views.</p>
 ${performancePlayer(score,3,'Blacker Vespers','4:00')}
 <div class="quicklinks">${[[15,'First bass'],[157.5,'Drums return'],[208.125,'Two-beat rest'],[232.5,'Last kick']].map(([time,name])=>chapter(score,time,`${name} ↗`)).join('')}</div>
 <h2>Follow the eight scenes</h2><p>${score.trailer?'Scene cards and cue links open the full video on YouTube at that point. The trailer and stills work offline':'Select a frame to play its section'}. At 64 BPM, eight bars of 4/4 take exactly 30 seconds.</p>
 <div class="tiles">${scenes.map(([name,copy],i)=>chapter(score,30*i,`<img src="${score.parts[i]}" alt=""><div><span class="eyebrow">${Math.floor(i/2)}:${i%2?'30':'00'} · Bars ${8*i+1}–${8*i+8}</span><h3>${name}</h3><p>${copy}</p></div>`,true)).join('')}</div>
 ${performanceNavigation(score)}
 ${libraryLinks(score.patch)}
 ${recordPerformance()}
 <h2>Try it in Rack</h2>
 <div class="twos">${[
 ['Share one clock','Melody sends its clock to Drums and Visual score. Jump between Shift + 2 and Shift + 5 to compare the playheads. Stop with RUN and tap RST before another take.'],
 ['Write a bar of light','On Visual score (Shift + 5), select track 8. Each step lasts one bar at ×¼. Change the velocity of a single step and watch the final Blend fade between the dark background and the composite. Keep the note active so its velocity reaches the output.'],
 ['Build the center','Press Shift + 6 for Center flower. A flower morphs into a circle. Track 1 sets the petal count, track 2 sets MORPH and track 3 sets RINGS. Lower MORPH to reveal the petals.'],
 ['Set the orbit','Satellites (Shift + 7) repeats a circle around the center. Track 4 changes POLAR and track 5 scales the circle. Lower track 5 to pull the outer rings back from the central flower.'],
 ['Color the interference','Blend the two RINGS outputs with Difference. Multiply by ridged Noise and screen a little of the same texture back in. The lower pad envelope controls the Multiply mix. Follow the textured field into Palette (Shift + 8). The four patched stops move through different hues with the chord voicing.'],
 ['Choose what lingers','Track 7 controls the previous-frame mix in Feedback. Lower its velocity in the break to shorten the trails. Restore it and compare the edges as the satellites contract.']
 ].map(([name,body],i)=>`<div class="note"><h3>${no(i)} · ${name}</h3><p>${body}</p></div>`).join('')}</div>
 <h2>Play the colors with the chords</h2>
 <p>Jump to the verse at 0:30. Listen for D minor, B♭, G minor and A major. Each chord lasts two bars. The colors follow the actual pitches, so changing a voicing can change the palette even if the chord name stays the same.</p>
 <div class="twos"><div class="note"><h3>Expand the pitch range</h3><p>Find the two VCV Mix modules labeled A and B beside Ridged noise. On A, connect three copies of V/OCT 2 and three copies of V/OCT 3 from Melody. On B, connect V/OCT 3 to all six inputs. Each mixer sums the voltages so small pitch intervals give visible hue changes.</p></div>
 <div class="note"><h3>Choose four moving stops</h3><p>Set the four Color Sources to HSV and use bipolar ±5 V on HUE. The first sum controls stops 2 and 5. The second controls stops 3 and 6. Stop 6 runs in reverse. Disconnect stop 3 to compare the live background with its stored color. The endpoints stay fixed.</p></div></div>
 <h2>Follow the instruments</h2>
 <div class="twos"><div class="note"><h3>Bass · Ripple</h3><p>The bass envelope opens X displacement on Bass ripple. V/OCT 1 sets ripple phase. Lower the displacement depth to keep more of the original rings. The high bell envelope adds color separation.</p></div>
 <div class="note"><h3>Lead trace · Shift + 9</h3><p>V/OCT 5 sets the horizontal frequency in XY mode. The lead envelope controls both radius and Screen mix. The bell envelope brightens the line. Set the Screen mix depth to zero and reduce its offset to isolate the rings.</p></div>
 <div class="note"><h3>Kaleidoscope · Shift + 0</h3><p>Coordinates sends X and Y to Vector warp in Vector mode. The fourth voice’s envelope turns the mirrored sectors. On Visual score (Shift + 5), raise track 6 velocity to hear the same notes against the folded picture, then lower it to return to the flower.</p></div>
 <div class="note"><h3>Upper pad · Zoom</h3><p>Voice 7 opens the final Transform zoom during the chorus and finale. Compare 1:30 with 2:00. The same geometry fills the frame and then pulls away as the sustained voice releases.</p></div></div>
 <h2>Give each drum one job</h2><p>Each gate from Drums also feeds an ADSR. Follow the five envelopes from left to right. Shorten RELEASE on Kick env to make the flower snap back faster.</p>
 ${[['Kick','Center · A SIZE XY'],['Snare','Center · TWIST'],['Hi-hat','Screen Blend · MIX'],['Metal','Feedback · ROTATION'],['Tom','Outer circles · A ROTATE']].map(([name,target],i)=>`<div class="cable"><strong>Gate ${i+1} · ${name}</strong><span>→</span><span>${target}</span></div>`).join('')}
 <div class="issue"><b>Check your patch</b>If the picture stutters, lower Format Master to 1280 × 720 or 640 × 360. Leave Drift at 64 BPM. Reset restarts the arrangement. The rotating fields and feedback can still differ between performances.</div>
 <p class="quicklinks">${['DistanceField','Noise','Blend','ColorSource','ColorRamp','VectorScope','Coordinates','Warp','Transform','Feedback'].map(k=>`<a href="#${k}">${db[k].name} ↗</a>`).join('')}</p>`
 $('#scoreDownload').href='data:application/octet-stream;charset=utf-8,'+encodeURIComponent(rackJSON(score.patch))
}
function workshop(){
 document.title='SDF Workshop · Signal Cult'
 const card=(key,title,copy)=>`<article><h2>${title}</h2><div class="preview"><figure class="motion"><video controls loop muted playsinline preload="none" aria-label="${title}" poster="${lessons[key].poster}" src="${lessons[key].clip}"></video><figcaption>480 × 270 · @@PREVIEW_FPS@@ fps · 3 seconds</figcaption></figure><div>${copy}<button class="cta" onclick="downloadLesson('${key}')">Download ${key}.vcv ↓</button></div></div></article>`
 view.innerHTML=`<div class="eyebrow">Tutorials · Four patches</div><h1>SDF Workshop</h1>
 <p class="lead">A mask tells you which pixels are inside. A signed distance field also tells you how far each pixel lies from the edge. That extra information lets you grow an outline, carve a moving hole or color the space around a shape.</p>
 <p>Start with a silhouette in <a class="accent" href="#Media">Media</a> or build your own with <a class="accent" href="#DistanceField">Distance Field</a>. Each of its two shapes has 37 starting forms, independent transforms and CV. Combine the two, then send DIST into <a class="accent" href="#SdfBoolean">SDF Boolean</a> to keep building.</p>
 ${libraryLinks(lessons.Ghost.patch)}
 <p>Shift+6 selects Combine in Ghost and Shape in Bloom, Orbit and Tiles. Shift+1 returns to Result in all four patches.</p>
 <h2>Import a black-and-white image</h2>
 <div class="steps">${[['Mask','1 · Media OUT','White subject on black'],['Dist','2 · Distance Transform DIST','Dark inside, 50% gray at the edge, light outside'],['Cut','3 · SDF Boolean KEY','A rotating star cuts the silhouette']].map(([key,title,caption])=>'<figure><img src="'+lessons[key]+'" alt="'+caption+'"><figcaption><b>'+title+'</b><br>'+caption+'</figcaption></figure>').join('')}</div>
 <p>Open Ghost.vcv, then load <a class="accent" download="Ghost.svg" href="${lessons.svg}">Ghost.svg ↓</a> in Media. You can also load your own PNG. The patch leaves the file path empty so it works on another machine.</p>
 <p>Patch Media OUT to <a class="accent" href="#DistanceTransform">Distance Transform</a> IN. Use Luma at 50% for white on black, Inverted luma for black on white, or Alpha for a transparent background. Adjust THRESHOLD to move the boundary. RANGE sets how far the field extends in pixels on either side. The result follows the image resolution.</p>
 ${card('Ghost','01 · Cut a glowing ghost','<p>Send the imported DIST to A and the spinning star’s DIST to B. Select Subtract. Feed the resulting DIST into Color Ramp. The white stop at 50% traces both the outline and the new hole.</p><p>Try switching B to Union. Move the star beyond the edge and watch the silhouette grow.</p>')}
 ${card('Bloom','02 · Twist a flower into a vortex','<p>Choose Flower with eight petals. TWIST bends the petals as they move away from the center. SPIN turns the flower. Use RINGS to drive <a class="accent" href="#ColorRamp">Color Ramp</a>.</p><p>Set TWIST to zero, then sweep it through negative values to reverse the curl.</p>')}
 ${card('Tiles','03 · Make a moving stencil','<p>Subtract a circle from a six-sided polygon. Repeat it five times horizontally and three vertically. Send KEY into the <a class="accent" href="#Blend">Blend</a> mask to reveal moving stripes over colored noise.</p><p>Raise B SIZE until the circle breaks through the sides. One control changes every tile.</p>')}
 ${card('Orbit','04 · Counter-rotate a gear and a star','<p>Cut a five-point star out of a nine-tooth gear. Set the two SPIN controls to opposite signs. GRAD feeds Color Ramp, so the bevel catches a different color from the flat face.</p><p>Stop B SPIN to hold the hole still while the teeth turn. Try a wider BEVEL.</p>')}
 <footer class="row"><a href="#DistanceField">Distance Field</a><a href="#DistanceTransform">Distance Transform</a><a href="#SdfBoolean">SDF Boolean</a></footer>`
}
function downloadLesson(key){SCManual.download(key+'.vcv',lessons[key].patch)}
const cableKinds=[
 ['#d1d1d5','#492252','Channel','One component from Split or the alpha output of Color Synth.','One narrow ring',[3]],
 ['#343438','#eeeeee','Mask','A mask input or a KEY output from Distance Field or SDF Boolean.','Two narrow rings',[3,3]],
 ['#ff8126','#101012','Signed distance','A DIST output or an operand on SDF Boolean.','Three narrow rings',[3,3,3]],
 ['#e548d0','#101012','Image','A full picture, coordinates or video feedback.','Two wide rings',[7,7]],
 ['#24d9dc','#101012','Vector','Geometry and attributes passed between VEC ports before rasterization.','Narrow–wide–narrow',[3,7,3]]
]
function cableDrawing(i,key){
 const [color,stripe,,,,bands]=cableKinds[i]
 return `<svg width="100%" height="40" viewBox="0 0 220 40" aria-hidden="true">
<path d="M10 15 Q110 38 210 15" stroke="${i===1?'#97979d':'#0a0a0c'}" fill="none" stroke-width="14"/>
<path d="M10 15 Q110 38 210 15" stroke="${color}" fill="none" stroke-width="12"/>
<defs><mask id="digital-stripe-mask-${key}" maskUnits="userSpaceOnUse" x="0" y="0" width="220" height="40"><path d="M10 15 Q110 38 210 15" stroke="white" fill="none" stroke-width="12"/></mask></defs><g mask="url(#digital-stripe-mask-${key})">${Array.from({length:17},(_,j)=>`<path d="M${j*14-8} 0l18 40" stroke="${stripe}" stroke-width="4"/>`).join('')}</g>
${[0,1].map(side=>`<g transform="translate(${side?210:10} 15) scale(${side?-1:1} 1) rotate(12)">
<rect x="-7" y="-10" width="32" height="20" rx="3" fill="#080809" stroke="#828287"/>
${bands.map((width,j)=>`<rect x="${9-(bands.reduce((a,b)=>a+b,0)+3*(bands.length-1))/2+bands.slice(0,j).reduce((a,b)=>a+b,0)+3*j}" y="-7" width="${width}" height="14" fill="white"/>`).join('')}</g>`).join('')}</svg>`
}
function digitalCables(){
return `
<p>Right-click the active <a class="accent" href="#FormatMaster">Format Master</a> and open <b>Video cable appearance</b>. Choose <b>Native Rack</b> for plain cables, <b>Signal markers</b> for rings at both ends, or <b>Digital spiral</b> for rings and diagonal stripes. New masters start with Digital spiral. The patch saves your choice. Older patches with digital cables switched off open with Native Rack.</p>
<p>Connect Pattern OUT to Split IN. Switch styles and change the cable color in Rack. The color and routing stay yours. In Digital spiral, each repeat shows 11 parts of the underlying cable and 5 parts of contrast. These examples use the Signal Cult palette. Socket rings use Rack palette slots 5–9 even when unplugged. Output rings are wider.</p>
<p>Choose an analog mode on Split IN to remove the markings from this cable, then choose Auto to restore them. Tension and opacity follow Rack. Hover over a connected jack to see its cable at full opacity.</p>
<div class="twos">${cableKinds.map(([,,name,description,marking],i)=>`<div class="note">
${cableDrawing(i,i)}
<h3>${marking} · ${name}</h3>${description}</div>`).join('')}</div>
<details class="setup"><summary>Compare all five cable types in Rack</summary>
<figure><img style="width:100%" src="@@CABLE_MARKERS_DARK@@" alt="Image, Channel, Mask, Vector and Distance connections in Rack"><figcaption>Dark panels · Signal markers</figcaption></figure>
<figure><img style="width:100%" src="@@DIGITAL_CABLES_DARK@@" alt="Image, Channel, Mask, Vector and Distance connections in Rack"><figcaption>Dark panels · Digital spiral</figcaption></figure>

<figure><img style="width:100%" src="@@CABLE_MARKERS_LIGHT@@" alt="Image, Channel, Mask, Vector and Distance connections in Rack"><figcaption>Light panels · Signal markers</figcaption></figure>
<figure><img style="width:100%" src="@@DIGITAL_CABLES_LIGHT@@" alt="Image, Channel, Mask, Vector and Distance connections in Rack"><figcaption>Light panels · Digital spiral</figcaption></figure>

</details>
<p><a href="#analog-video">Analog video over Rack cables ↗</a> explains the voltages on IMAGE, MASK and CHANNEL outputs.</p>
<p>The output usually sets the markings. A picture patched into MASK gets two narrow rings. A cable into A, B, C or D on SDF Boolean gets three narrow rings. On stacked outputs, the top plug shows the rings.</p>`
}
function hasVideoField(m){
 return m?.ref && Object.values(m.ref).some(r=>r[2].startsWith('Field modulation video'))
}
videoHelp('sockets','Controls & sockets','locate CV IN badge NO CV internal ranges default rounding',
 id=>!!db[id]?.ref,()=>`<p>Select a name marked ⌖ to locate the control, or its CV IN badge to locate the matching jack. NO CV means there is no dedicated CV input. Some controls appear only in another mode or menu. Rack ranges are internal parameter values. The displayed value can use different units. A CV badge identifies the input paired with the control. On stepped parameters the result is rounded.</p>`)
videoHelp('modulation','CV modulation','Ctrl right-click depth offset bipolar CV sets value Add to knob fader',
 id=>Object.keys(db[id]?.cv||{}).length>0,()=>`<p>Hold Ctrl (Command on macOS) and right-click an unlocked CV knob or fader. You can also choose <b>CV modulation…</b> from its right-click menu.</p>
<p>Open <b>Signal Cult Video default range</b> to choose 0–10 V (factory default) or ±5 V for direct CV on new Signal Cult Video modules in this Rack profile. Existing modules keep their settings. Use <b>Direct CV range</b> to change just the current control. Saved patches and presets recall their own ranges.</p>
<p><b>CV sets value</b> maps 0–10 V or ±5 V across the parameter. For a bipolar LFO choose ±5 V, 100% depth and zero offset. <b>Add to knob</b> adds a scaled voltage to the base. This mode uses the incoming voltage directly, regardless of the unipolar or bipolar selection. With a cable connected, zero depth in direct mode gives the midpoint, while zero depth in additive mode keeps the base. Offset still applies in both modes.</p>
<p><b>Depth</b> controls the sweep. At 50% in direct mode, the sweep covers 25–75%. <b>Offset</b> shifts that range. <b>Inverted</b> reverses it. Watch the arc for the range and the dot for the live value.</p>
<div class="twos"><figure><div class="cvpic"><img data-fill-crop alt="Frequency CV menu at 50 percent depth, plus ten percent offset and bipolar range" src="@@CV@@"></div><figcaption>Ctrl-right-click a CV knob or fader to open the modulation menu.</figcaption></figure><div class="note"><span class="eyebrow">Worked example · Pattern</span><h3>Limit the sweep</h3><p>Connect an LFO with a −5 V to +5 V output. Select CV sets value and ±5 V. Use 50% depth and +10% offset.</p><p>Frequency spans 1 to 48. With these settings the LFO sweeps from about 17.5 to 41 cycles. Invert the direction to make the pattern spread out as voltage rises.</p><p>For a sweep around the knob position, select Add to knob and start with a small depth.</p></div></div>`)
videoHelp('fields','Video field modulation','FLD A B C D luminance channel depth replace invert polarity',
 id=>hasVideoField(db[id]),()=>`<p>Patch up to four images into FLD A–D. Ctrl-right-click a supported knob and open Video field. Select a source A–D for this knob, then luminance, red, green, blue or alpha. Raise depth from zero. Add offsets the knob value. Multiply scales it. For these modes Bipolar makes middle gray neutral. Unipolar starts at black. Replace blends from the knob to the full black-to-white parameter range and ignores polarity. Invert flips the input. Offset shifts the result and MIN / MAX limit it. Rack CV sets the base value first. One source per knob. Other knobs can use different images. Disconnecting the selected source restores the base value. <a href="#Coordinates">Compare four routes</a>.</p>`)
videoHelp('locks','Parameter locks','Shift right-click unlock parameter presets',
 id=>!!db[id]?.looks,()=>`<p>On CRT SIM, Broken FM, Raster Rupture, Grid Rot and Bucket Rot, hold Shift and right-click the knob center. A black padlock on a white badge, a red ring and a red label confirm the lock. You can also right-click the knob and choose <b>Lock against presets and CV</b>. The knob holds its saved base value even with CV connected. Dragging, double-click reset and this module’s own preset changes leave it alone. Scenes skips locked knobs. Locking a knob during a fade stops it at its current value. Unlock it and recall the scene again to move it.</p>
<p>Repeat the gesture or right-click and choose <b>Unlock parameter</b>. Rack saves locks in the patch. A full module reset clears them.</p>
<p><b>Try it in CRT SIM</b> · Lock MASK TYPE and switch between two factory looks. The phosphor mask stays selected. Enable CRT to see it. Pitch and brightness can still change.</p>`)


videoHelp('cables','Digital video cables','sleeves spiral mask channel vector distance image',
 id=>id==='FormatMaster',digitalCables)
videoHelp('attributes','Attribute mapping','index random selection layer text character add modulate CV',
 id=>['VectorTransform','VectorStyle'].includes(id),()=>`<p>Index follows object order. Random gives each object a stable value. Selection carries the weight set by <a href="#VectorSelect">Vector Select</a> (default 1). Layer identifies which input of <a href="#VectorMerge">Vector Merge</a> an object came from. Choose Add for an offset or Modulate CV to vary the voltage response. Bipolar centers the input at 0.5. Unipolar starts at zero. Choose None to remove a mapping.</p><p>Connect <a href="#VectorText">Text</a> to add Character, Word, Line, In word, In line, Word length, Advance, Width, Height, Baseline, Random word and Random line. A group takes its first visible character as its reading position. Sizes are relative to the largest visible value. Random word and Random line give every character in the same word or line a shared value.</p>`)
videoHelp('sharing','Video sharing','Spout Syphon PipeWire Linux macOS Windows DMA-BUF SHM',
 id=>['VideoSend','VideoReceive'].includes(id),()=>` <h2>Check the connection</h2><p>Try <a href="#Pattern">Pattern</a> → <a href="#VideoSend">Video Send</a> and <a href="#VideoReceive">Video Receive</a> → <a href="#Monitor">Monitor</a>. Select the same name on both sides. Check the preview and dimensions. If the picture is upside down, right-click one module and select Flip vertically.</p>
 <p>Windows uses Spout. The macOS packages on GitHub include Syphon for Intel and Apple Silicon. On macOS and Linux, Active sender chooses the first available server and keeps it until disconnection. Use distinct names. The stream carries live video with alpha. Route audio separately. For repeatable offline renders, record the source first.</p>
 <p><strong>Syphon off on macOS?</strong> The red stop sign means this build cannot share video. <b>Open manual</b> brings you here. Get the <a href="https://github.com/rewired/signal-cult-rack/releases/latest">GitHub release</a> for your Rack architecture or <a href="https://github.com/rewired/signal-cult-rack#build">build Signal Cult from source</a> on a Mac. You can also leave Syphon off. The patch keeps your sender name and flip setting.</p>
 <h2>PipeWire on Linux</h2><p>Start PipeWire and a session manager such as WirePlumber. Choose a video source that offers packed BGRA. <b>DMA-BUF</b> shares a linear buffer on compatible EGL contexts. <b>SHM</b> transfers the same pixels through shared memory, including on GLX. <b>Waiting</b> means there is no negotiated stream yet. <b>Offline</b> means the daemon is unavailable. <b>No PipeWire</b> means the runtime library is missing. Both modules retry a disconnected session.</p>`)
videoHelp('camera','Camera paths & palettes','orbit fly through zoom turntable labyrinth lighting',
 id=>['Fractal','DistanceField3D'].includes(id),()=>{
 const pairs=db.Fractal.palettes.flatMap((item,i)=>[
  {...item,note:'Fractal · Mandelbulb'},{...db.DistanceField3D.palettes[i],note:'Distance Field 3D · Torus'}])
 return `<h3>Move the camera or the object</h3>
 <p><b>Orbit</b> moves the camera around the target. <b>Turntable</b> rotates the object under the light. Compare the highlights on the same face.</p>
 <p><b>Fly through</b> moves the camera toward the target and back. <b>Zoom</b> changes the lens from 1× to 8× and back. Only moving the camera changes perspective. <b>Labyrinth</b> follows a corridor in Fractal only.</p>
 <p>For the complete path gallery, open <a href="#Fractal">Fractal</a> or <a href="#DistanceField3D">Distance Field 3D</a>. In Rack a rate of 0.05 Hz gives one cycle in 20 seconds. RESET starts it again.</p>
 <h2>Compare palettes</h2><p>Hue and Color Rate are zero. Only Palette changes. Compare the ridges of the Mandelbulb with the smooth surface of the torus.</p>
 ${visualGrid(pairs,{pair:true})}
`
})
videoHelp('signature','Compare signature effects','Broken FM CRT SIM Raster Rupture Grid Rot Bucket Rot presets slider',
 id=>!!db[id]?.looks,effectGuide)

const moduleGroups=new Map()
for(const id of keys){
 const {group}=panels[id]
 if(!moduleGroups.has(group))moduleGroups.set(group,[])
 moduleGroups.get(group).push(id)
}
function moduleCard(id){
 const {name,output}=panels[id]
 const card=document.createElement('a')
 card.className='card'
 card.href='#'+id
 card.innerHTML=`<span class="module-picture">
  <img loading="lazy" alt="">
  <span class="loading-preview">Loading…</span>
 </span><div><h3>${E(name)} ↗</h3></div>`
 const img=card.querySelector('img')
 const status=card.querySelector('.loading-preview')
 if(!output)img.className='panel-preview'
 img.onload=()=>status.remove()
 img.onerror=()=>{status.textContent='Preview unavailable'}
 const {assets,theme}=SCManual.getState()
 img.src=output || assets[id+'-'+theme]
 return card
}
function home(){
view.innerHTML=`@@INTRODUCTION@@
@@COMBINED_INSTALL@@
<div class="note"><h3>macOS · Apple Software Renderer</h3><p>When Rack uses Apple’s software renderer, Signal Cult uses a temporary workaround to reduce shader compilation delays. The first picture may still take time to appear. Hardware-accelerated rendering is unaffected.</p></div>
<h2 id="rings">Make moving rings</h2>
<p>Start with an empty Rack patch. Add the three modules below and connect one cable. This exercise uses the Video modules in Signal Cult.</p>
<div class="hero"><img src="@@INTRO@@" alt="The first patch in Rack with the cable key, GOTO, GLUE, Format Master, Pattern and Monitor. An image cable connects Pattern OUT to Monitor IN."></div>
<div class="steps"><div><a class="eyebrow" href="#FormatMaster">01 · Format Master ↗</a><h3>Set the canvas</h3>Under Preview, choose Free, enter 480 × 270 and select 24 fps. A red project LED is fine for preview. Choose a folder before recording. Leave both sockets empty. The master works across the patch.</div><div><a class="eyebrow" href="#Pattern">02 · Pattern ↗</a><h3>Generate rings</h3>Choose Rings. Set Frequency to 6 and Speed to 0.18 Hz. The magenta ring around OUT marks an image connection.</div><div><a class="eyebrow" href="#Monitor">03 · Monitor ↗</a><h3>See the result</h3>Drag from Pattern OUT to Monitor IN. Stop Speed at zero, then try a negative value. The rings reverse direction.</div></div>
<div class="row"><button class="cta" onclick="download('Pattern')">Download first patch ↓</button><p>Prefer a ready-made patch? For its labels, shortcuts and cable key, also install the modules listed below. Choose File → Open in Rack and select the .vcv file.</p></div>
${libraryLinks(db.Pattern.patch)}
<h2>Explore the finished videos</h2>
<div class="quicklinks" id="musicTutorials">
<b>Music video tutorials</b>
<a href="#labyrinth">Fly through a fractal ↗</a>
<a href="#blacker">Blacker Vespers ↗</a>
<a href="#druckkammer">Druckkammer ↗</a>
</div>
${['https:','http:'].includes(location.protocol)?`<div class="quicklinks" id="musicVideos">
<b>Watch on YouTube</b>
<a href="https://youtu.be/${labyrinth.youtube}" target="_blank" rel="noopener">The Architecture of Silence ↗</a>
<a href="https://youtu.be/${score.youtube}" target="_blank" rel="noopener">Blacker Vespers ↗</a>
<span><a href="https://youtu.be/${pressure.youtube}" target="_blank" rel="noopener">Druckkammer ↗</a> (flashing images)</span>
</div>`:''}
<p>Live connections · <a href="#VideoSend">Video Send</a> · <a href="#VideoReceive">Video Receive</a> · <a href="#Splice">Theia Bridge (experimental)</a></p>
<h2>Vector scenes, 3D and programmable shaders</h2>
<p>Start with these chapters to explore the additions in Signal Cult 2.1.4.</p>
<ul><li><a href="#VectorSvg">SVG</a> imports artwork with separate pivots, <a href="#VectorMerge">Vector Merge</a> combines layers, <a href="#VectorSelect">Vector Select</a> targets individual objects and <a href="#VectorStyle">Vector Style</a> assigns their colors and outlines.</li><li><a href="#VectorShape">Shape</a> creates ten primitives. <a href="#VectorRender">Vector Render</a> produces VIDEO, MASK, ID and DIST, and VEC tooltips show a preview of the geometry.</li><li><a href="#TextCue">Text Cue</a> drives Text with lyrics, subtitles or triggered lines.</li><li><a href="#Mesh">Mesh</a> plays animated GLB models and supports video-driven materials and diagnostic render passes. <a href="#MeshCV">Mesh CV</a> adds animation, morph and material modulation.</li><li><a href="#ShaderRite">Shader Rite</a> runs custom GLSL for video, control and stereo sound. Dock <a href="#ShaderRiteAudio">Shader Rite Audio</a> on its left for live stereo analysis, clock and triggers. Up to four <a href="#ShaderRiteCV">Shader Rite CV</a> expanders add 32 parameter inputs and 32 voltage outputs.</li></ul>
<h3>Playback and stability in 2.1.4</h3><p>Monitor initializes the floating preview's OpenGL state independently, including while Rack's module browser is open. This addresses <a href="https://github.com/rewired/signal-cult-rack/issues/1">the black external window reported in issue #1</a>. Mesh includes material, transparency, animation reset and model-switching corrections, Vector Render batches and caches scene geometry, and Shader Rite includes compilation, file-watch, memory and OpenGL compatibility improvements. Recorder also includes corrections for replaying captured expander controls.</p>
<p>${SCManual.helpButton("cables")} Compare native cables, signal markers and digital spirals.</p>
<p><a href="#analog-video">Analog video over Rack cables ↗</a> · See a picture on a scope, filter it or patch a VCO into Monitor.</p>
<h2>Rack cable colors</h2>
<p>Each patch includes <a class="accent" href="https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey">Inklen Cable Colour Key ↗</a> at the far left of the top row. While dragging a cable, press a number to choose its color. Keys 1–4 follow Omri Cohen’s cable color convention. Signal Cult adds keys 5–9 for video. If Rack keeps your own colors, enable loading colors and key mappings in Inklen, then load <a download="signal cult.vcvm" href="@@PALETTE@@">signal cult.vcvm</a> via the module’s preset menu. This changes the Rack palette.</p>
<div class="quicklinks"><span><span style="color:#f3374b">●</span> 1 · Red · Audio</span>
<span><span style="color:#ffb437">●</span> 2 · Yellow · V/oct pitch</span>
<span><span style="color:#00b56e">●</span> 3 · Green · Modulation and envelopes</span>
<span><span style="color:#3695ef">●</span> 4 · Blue · Clock, gates, triggers and reset</span>
<span><span style="color:#e548d0">●</span> 5 · Magenta · Video</span>
<span><span style="color:#343438;-webkit-text-stroke:1px #999">●</span> 6 · Charcoal · Masks and keys</span>
<span><span style="color:#ff8126">●</span> 7 · Orange · Signed distance</span>
<span><span style="color:#d1d1d5">●</span> 8 · Light gray · Individual channels and alpha</span>
<span><span style="color:#24d9dc">●</span> 9 · Turquoise · Vector geometry and attributes</span></div>
<p>The numbers above are keyboard shortcuts. For example, press 5 for magenta when you patch an image. Two wide white rings on the sleeve identify the image signal. On Signal Cult sockets, the plug LED lights steadily in the cable's primary color when both ends are connected and turns off when the connection is incomplete. CV polarity and signal level do not change this indicator.</p>
<h2>CV controls</h2>
<p>Choose a topic for a panel walkthrough. You can also open these guides beside the panel in each supported chapter.</p>
<div class="row">${SCManual.helpButton('cv-position')}${SCManual.helpButton('cv-influence')}</div>
<p>Double-click the center to restore the parameter default. Double-click the outer ring to set Influence to 0% without moving the base. The context menu also offers <b>Clear Influence</b>. New modules keep their original starting values.</p>
<p>Try this with Pattern. Patch an LFO into FREQUENCY and watch the live dot move. Double-click the ring. The sweep stops. With a cable connected, <b>CV sets value</b> now uses the midpoint and <b>Add to knob</b> uses the saved base. Both modes still apply Offset.</p>
<h2>Knob shortcuts</h2>
<div class="row"><span id="locks">Shift + right-click · ${SCManual.helpButton('locks')}</span>
<span id="cv">Ctrl + right-click · ${SCManual.helpButton('modulation')}</span></div>
<h2>Read the panel</h2><div class="twos">
<div class="note"><h3>Picture or voltage?</h3>Colored socket rings identify video signals: magenta for images, charcoal for masks and keys, orange for signed distance, light gray for channels and alpha, and turquoise for vector geometry. The light socket group marks outputs in the dark theme. Plain jacks carry CV, audio or triggers. A picture can be a mask, color source or displacement field. With Rack tooltips enabled, hover over a video output to see its picture and pixel dimensions. Hover over a VEC input or output to see the geometry and element count. The thumbnail preserves the project aspect ratio and uses a neutral tint. If you see <b>No VEC scene</b>, check the upstream connection. To see the final colors, connect Vector Render’s VIDEO output to Monitor.</div>


<div class="note"><h3>Read the indicator</h3>The bright arc or fader segment shows the reachable range. The dot shows the live value. A dimmed Blend+ handle marks the stored value under direct CV. Drag the ring or fader track to change depth.</div>

<div class="note"><h3>Follow the picture</h3>Start with Monitor on the source. Move it one stage at a time until the fault appears. For alpha, place a bright layer behind the result. For trails, use Feedback. A cable returning to its own upstream source can create a loop error.</div></div>
<div class="note" id="fields">Use images to vary a control across the frame. ${SCManual.helpButton('fields')}</div>
<h2>Tutorials</h2><div class="tiles">${lessonIds.map(id=>`<a class="card" href="#${id}"><img loading="lazy" src="${id==='labyrinth'?labyrinth.parts[0]:id==='druckkammer'?pressure.parts[1]:id==='blacker'?score.parts[3]:id==='sdf'?lessons.Ghost.poster:id==='drum-visuals'?scope['BloomKit.png']:db[tutorials[id].key].output}" alt=""><div><h3>${E(lessonTitle(id))} ↗</h3></div></a>`).join('')}</div><h2>All video modules (${keys.length})</h2>
<p>Open a category to see patch results and panels. Choose a module for a tour of its controls.</p>
<div class="module-index">${Array.from(moduleGroups,([group,ids])=>`
 <details data-group="${E(group)}"><summary>${E(group)} (${ids.length})</summary>
  <div class="tiles"></div>
 </details>`).join('')}</div><footer>Signal Cult · @@INTERNAL@@ · English edition · Panel lettering in Oxanium, licensed under the SIL Open Font License.</footer>`
 for(const section of view.querySelectorAll('.module-index details')){
  section.addEventListener('toggle',()=>{
   const grid=section.querySelector('.tiles')
   if(section.open && !grid.childElementCount)
    grid.append(...moduleGroups.get(section.dataset.group).map(moduleCard))
  })
 }
}
function locate(id){
 const [x,y,name]=db[current].ref[id]
 const ring=$('#content .spot-ring')
 if(x<0 || !ring)return
 if(SCManual.getState().pins)$('[data-action="pins"]').click()
 ring.style.left=x/panels[current].size[0]*100+'%'
 ring.style.top=y/380*100+'%'
 ring.hidden=false
 ring.title=name
 ring.scrollIntoView({block:'center',inline:'center'})
}
function reference(q=''){
let m=db[current],html='',paired=new Set(Object.values(m.cv)),filter=$('#refmode').value
for(let [kind,title] of [['P','Controls'],['I','Other inputs'],['O','Outputs']]){
let rows=''
for(let [id,r] of Object.entries(m.ref)){
if(id[0]!==kind||paired.has(id))continue
let cv=m.cv[id],jack=cv?m.ref[cv]:null
if(filter==='cv'&&!cv||filter==='manual'&&(cv||kind!=='P')||filter==='ports'&&kind==='P')continue
let [x,y,name,min,max,base,def,...labels]=r
if(![name,jack?.[2]||'',...labels].join(' ').toLowerCase().includes(q.toLowerCase()))continue
let summary=id[0]=='P'?((labels.length?labels.join(' · '):'Rack range '+min+' to '+max)+'  /  Default '+def):''
if(name=='RASTER SIZE')summary='32 × 18 · 64 × 36 · 96 × 54 · 48 × 36 · 64 × 48 · 32 × 32 · 64 × 64 · 36 × 64 / Default 64 × 36'
if(name==='RESOLUTION PRESET'||name==='LEVEL RESOLUTION')summary='Aspect and pixel presets or Free (1–4096 px per side) / Default 1280 × 720'
if(name=='MODULATION STOP')summary='Stop 1 to 16, left to right / Default 1'
rows+='<div class="entry"><button '+(x>=0?'onclick="locate(\''+id+'\')"':'disabled')+'><b>'+({P:'CONTROL',I:'IN',O:'OUT'}[id[0]])+'</b>'+E(name)+(x>=0?' ⌖':'')+'<small>'+E(summary)+'</small></button>'
if(kind==='P')rows+=cv?'<button class="badge" title="'+E(jack[2])+'" aria-label="Locate '+E(jack[2])+'" onclick="locate(\''+cv+'\')">'+(jack[2].includes('V/oct')?'V/OCT':'CV IN')+' ⌖</button>':'<span class="absent">NO CV</span>'
rows+='</div>'
}
if(rows)html+='<h3>'+title+'</h3>'+rows
}
$('.ref').innerHTML=html||'No match'
}
const libraryNames={
 'Stoermelder-P1/Glue':'PackOne GLUE','Stoermelder-P1/Goto':'PackOne GOTO',
 'Inklen-CableColourKey/CableColourKey':'Inklen Cable Colour Key',
 'Valley/Plateau':'Valley Plateau','Fundamental/Mixer':'VCV Mix','Fundamental/ADSR':'VCV ADSR EG','Fundamental/Pulses':'VCV Pulses','Fundamental/VCA-1':'VCV VCA','Fundamental/VCO':'VCV VCO','Fundamental/VCF':'VCV VCF','Fundamental/Delay':'VCV Delay',
 'VultModulesFree/Trummor':'Vult Trummor','VultModulesFree/TrummorFM':'Vult Trummor FM','VultModulesFree/Trummor2':'Vult Trummor 2',
 'Fundamental/VCMixer':'VCV VCA Mix','Fundamental/8vert':'VCV 8vert','Fundamental/LFO':'VCV LFO'
}
function libraryLink(module,socket){
 const key=module.plugin+'/'+module.model
 return '<a class="accent" href="https://library.vcvrack.com/'+key+'" target="_blank" rel="noopener noreferrer"><strong>'+E(libraryNames[key]||module.model)+' ↗</strong>'+(socket?'<small>'+E(socket)+'</small>':'')+'</a>'
}
function exampleJumps(patch){
 const points=patch.modules.find(m=>m.model==='Goto')?.data.jumpPoints
 if(!points || patch.modules.some(m=>m.model==='PatchMaster'))return ''
 const labels=patch.modules.find(m=>m.model==='Glue').data.labels
 const jumps=points.map(({moduleId},i)=>{
  const label=labels.find(l=>l.moduleId===moduleId)
  return label?'<kbd>Shift+'+((i+1)%10)+'</kbd> '+E(label.text):''
 }).filter(Boolean)
 return '<p>'+SCManual.helpButton('example-patches')+' '+jumps.join(' · ')+'</p>'
}
function libraryLinks(patch){
 const modules=new Map()
 for(const a of patch.modules)if(!['Core','SignalCult'].includes(a.plugin))modules.set(a.plugin+'/'+a.model,a)
 return modules.size?exampleJumps(patch)+'<p class="quicklinks"><b>VCV Library</b>'+Array.from(modules.values(),a=>libraryLink(a)).join('')+'</p>':''
}
function route(m,currentModule=current){
let modules=m.patch.modules
function jack(c,type){
let a=modules.find(a=>a.id===c[type+'ModuleId']),k=a.model,id=(type==='output'?'O':'I')+c[type+'Id']
if(a.plugin==='Core'&&k==='AudioInterface2')return '<div><strong>VCV Audio 2</strong><small>To device · '+(c.inputId+1)+'</small></div>'
if(a.plugin!=='SignalCult'){
 const socket=k==='Pulses'?(c.outputId===10?'RUN gate':'RST gate'):
 k==='Logic'?(type==='input'?(c.inputId?'B':'A'):(c.outputId===0?'NOT A':'AND')):
 k==='CVMap'?'Display mode · input 1':
 k==='VCMixer'?(type==='input'?'Channel '+c.inputId:'Mix out'):
 k==='8vert'?'Channel 1 · '+type+' · −1×':
 k==='LFO'?(id==='O1'?'TRI · Triangle':'SAW · Sawtooth'):
 type==='input'?'Trigger':'Audio out'
 return libraryLink(a,socket)
}
let row=currentModule==='TimeField'&&['TimeField','Pattern'].includes(k)?(a.pos[1]?'Lower · ':'Upper · '):''
if(!row){
 const peers=modules.filter(n=>n.model===k).sort((a,b)=>a.pos[0]-b.pos[0])
 if(currentModule==='Feedback'&&k==='Monitor')row=a.pos[1]?'Mask · ':'Result · '
 else if(currentModule==='BlendPlus'&&k==='Monitor')row=['A · ','B · ','MSTR · '][peers.indexOf(a)]
 else if(peers.length>1)row=(peers.indexOf(a)+1)+' · '
}
return '<a href="#'+k+'"><strong>'+row+db[k].name+'</strong><small>'+E(db[k].ref[id][2])+'</small></a>'
}
return m.patch.cables.map(c=>'<div class="cable">'+jack(c,'output')+'<span>→</span>'+jack(c,'input')+'</div>').join('')
}
const presetSource='@@SOURCE@@'
const {visualCard,visualGrid}=SCManual
function shapeGuide(){
 const shapes=[
 [
  "Circle",
  "<circle r=\"40\"/>"
 ],
 [
  "Rectangle",
  "<rect x=\"-40\" y=\"-40\" width=\"80\" height=\"80\"/>"
 ],
 [
  "Triangle",
  "<path d=\"M0 -40L40 40H-40Z\"/>"
 ],
 [
  "Polygon",
  "<polygon points=\"0,-40 38,-12 24,32 -24,32 -38,-12\"/>"
 ],
 [
  "Star",
  "<polygon points=\"0,-40 10.6,-14.6 38,-12 17,5.6 24,32 0,18 -24,32 -17,5.6 -38,-12 -10.6,-14.6\"/>"
 ],
 [
  "Ring",
  "<circle r=\"29\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"22\"/>"
 ],
 [
  "Rounded",
  "<rect x=\"-40\" y=\"-40\" width=\"80\" height=\"80\" rx=\"18\"/>"
 ],
 [
  "Line",
  "<path d=\"M-40 0H40\" stroke=\"currentColor\" stroke-width=\"4.5\"/>"
 ],
 [
  "Arc",
  "<path d=\"M-39.51 -6.26A40 40 0 0 1 39.51 -6.26\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"4.8\"/>"
 ],
 [
  "Cross",
  "<path d=\"M-18 -40H18V-18H40V18H18V40H-18V18H-40V-18H-18Z\"/>"
 ]
]
 const cards=shapes.map(([name,path],i)=>{
  const svg='<svg xmlns="http://www.w3.org/2000/svg" viewBox="-96 -54 192 108" color="white" fill="white">'+path+'</svg>'
  return {name,src:'data:image/svg+xml,'+encodeURIComponent(svg),note:(i*10/9).toFixed(2)+' V'}
 })
 return `<section class="sc-guide"><h2>Shape CV reference</h2>
 <p>Set Shape to Circle and Influence to +100%. Patch a constant voltage to Shape CV. Each sketch shows a target voltage rounded to two decimals. The shape changes halfway between targets. Moving the base shifts the selection. Negative Influence reverses the direction.</p>
 <p>Aspect 1 · Sides 5 · Detail 0.45. For the original 2.1.3 layout at these settings use 0, 5 and 10 V for Circle, Rectangle and Triangle.</p>
 ${visualGrid(cards)}</section>`
}

function samples(items,notes=[]){
 return visualGrid(items.map(({name,images},i)=>({name,src:images[0],note:notes[i]})))
}

function fieldOperations(){
 // Same 480 × 270 frame as the captured masks. The 216 px shapes overlap by 92 px.
 const inputs = [
  ['A · Circle','<circle cx="177.5" cy="135" r="108"/>'],
  ['B · Square','<rect x="194.5" y="27" width="216" height="216"/>']
 ].map(([name,shape])=>({name,src:'data:image/svg+xml,'+encodeURIComponent(
  '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 480 270" fill="white">'+shape+'</svg>')}))
 const notes=['Blend the two distance fields halfway.','Keep everything inside either shape.',
  'Keep only the overlap.','Cut the square out of the circle.','Keep both shapes except the overlap.',
  'Round the join between the two outlines.','Round the cut where B meets A.','Soften the corners of the overlap.']
 return visualGrid(inputs,{pair:true})+samples(db.SdfBoolean.gallery,notes)
}
function operations(m){
 const notes=['Only the sphere remains.','Keep both volumes.','Keep the common volume.',
  'Cut the box out of the sphere.','Cut the sphere out of the box.',
  'Remove the shared volume from both shapes.','Halfway from sphere to box.']
 return `<h2 data-guide="Combine">Combine two solids</h2>
 <p>Shape A is a sphere at X −0.32. Shape B is a box at X 0.42. Set BOOLEAN SMOOTHING to 0 and SHAPE MORPH to 50%. The two inputs show the endpoints of Morph.</p>
 ${visualGrid([{name:'A · Sphere',src:m.operations[0].src},{name:'B · Box',src:m.box}],{pair:true})}
 ${visualGrid(m.operations.map((item,i)=>({...item,note:notes[i]})))}`
}

function volumeComparisons(m,fractal){
 const paths=['The camera circles the target. Watch the light stay on the same faces.',
  'The camera travels toward the target and back. Nearby surfaces pass faster. Aim through an opening to avoid a blocked view.',
  'The camera stays put. Magnification rises from 1× to 8× and returns without parallax.',
  'The object rotates under fixed lighting. Watch the highlights move across its surface.']
 return `${fractal?'':operations(m)}
 <h2 data-guide="Camera paths">Camera paths</h2>
 <p>${fractal?'Menger Sponge':'Link'} · Yaw 9° · Pitch 6° · Distance 3.8. Each three-second clip shows one cycle. Open Camera paths &amp; palettes above for the five colour schemes and timing.</p>
 ${visualGrid(m.paths.map((item,i)=>({...item,note:paths[i]})))}`
}

function effectGuide(){
 const picks={BrokenFM:'03 BROKEN SIGNAL',RasterRupture:'Xerox Wake',CrtSim:'Worn tape',GridRot:'Glass Rain',BucketRot:'Wandering Wave'}
 const cards=Object.entries(picks).map(([id,preset])=>{
  const [name,src]=db[id].looks.find(([title])=>title===preset)
  return {name:db[id].name,src,note:name}
 })
 return `<section class="sc-guide gallery">
 <p>All five signature effects receive the same rings and coloured cells. Select a result to compare it with the original. Drag the divider or use the arrow keys. Each caption names the factory preset.</p>
 <figure class="effect-source"><img data-original src="${presetSource}" alt="Blue rings over coloured cells"><figcaption>Original · Pattern and Noise</figcaption></figure>
 ${visualGrid(cards)}
 <p>${Object.keys(picks).map(id=>'<a href="#'+id+'">'+E(db[id].name)+'</a>').join(' · ')}</p></section>`
}

function visualGuides(k,m){
 let body=gallery(m)+volumeStudies(m)
 if(k==='VectorScope')body='<section class="sc-guide">'+scopeGallery()+'</section>'

 if(k==='DistanceField')body+='<section class="gallery sc-guide"><h2 data-guide="Combine">Combine Shape A and Shape B</h2><p>Circle on A and Square on B. Morph is at 50% and smoothing is 22%. Compare the corners of each smooth result with the sharp version. <a href="#SdfBoolean">SDF Boolean</a> uses the same operations on external fields.</p>'+fieldOperations()+'</section>'
 return body
}
function findPreset(q){
 let count=0
 document.querySelectorAll('.factory .samples button').forEach(el=>{
 el.hidden=!el.textContent.toLowerCase().includes(q.trim().toLowerCase())
 if(!el.hidden)count++
 })
 $('.factory .matches').textContent=count+' / '+db[current].looks.length
}
function factory(m){
 if(!m.looks)return ''
 return `<section class="factory gallery sc-guide"><h2 data-guide="Factory presets">Factory presets</h2>
 <div class="sources"><figure><img data-original alt="Blue rings over colored cells" src="${presetSource}"><figcaption>Shared input · Pattern and Procedural Noise</figcaption></figure>
 <div><h3>Compare ${m.looks.length} looks</h3><p>Every preset receives this same still image with no external modulation. History starts empty. Frames are sampled at 24 fps after ${current==='BucketRot'?'4.5 seconds to fill the delay':'0.625 seconds'}. ${current==='BrokenFM'?'Some presets look identical in a still. Their differences can depend on movement, audio or modulation.':''}</p><p>Select any thumbnail and drag the divider to compare it with the original.</p></div></div>
 <div class="row"><input type="search" aria-label="Filter presets" placeholder="Find a preset" oninput="findPreset(this.value)"><span class="matches label">${m.looks.length} / ${m.looks.length}</span></div>
 ${visualGrid(m.looks.map(([name,src])=>({name,src})))}
 </section>`
}
function scopeCard(file,title,body,still=false){
 const pic=file==='ScanRow'?db.LumaProbe.demoPoster:file==='RasterOut'?db.LumaDrive.demoPoster:scope[file+'.png']
 const sound=file==='Kit'||file==='BloomKit'
 return visualCard({name:title,src:still?pic:scope[file+'.webm'],poster:still?null:pic,sound,note:body})
}
function converterViews(k){
 if(k==='LumaProbe')return '<div class="sc-grid scopeGrid">'+scopeCard('RowBefore','Source · Pattern','Follow a horizontal line 34% down the image. Each light band produces a peak. The probe samples one point at 63% across.',true)+scopeCard('ScanRow','Receiver · Waveform','AUDIO drives X. CV drives HUE. Set TIME to 18.18 ms, then double it to see twice as many cycles.',true)+'</div>'
 if(k==='LumaDrive')return '<div class="sc-grid scopeGrid">'+scopeCard('RasterBefore','Source · RGB','Split the original rings. Send only blue to the raster scanner.',true)+scopeCard('RasterGray','Processed blue','Use the bipolar AUDIO output. VCV 8vert inverts the voltage around zero. Send SYNC directly and delay it by one sample at the receiver.',true)+scopeCard('RasterOut','Result · Join','Patch the reconstructed image to B. Connect R, G and alpha directly from Split. Compare the colored bands and their edges.',true)+'</div>'
 return ''
}
function scopeGallery(includePatch=true){
 const items=[
 ['XY','X moves the beam horizontally and Y moves it vertically. Compare the loops with XYZ.'],
 ['XYZ','Tilt the figure to see Z shift the crossings in depth.'],
 ['Waveform','Read X from left to right. Change TIME to fit more cycles and EDGE to hold a crossing.'],
 ['Stereo','Compare the upper X and lower Y traces against the same time axis.'],
 ['Radial','Time runs around a circle. Peaks push the outline outward.'],
 ['Spiral','Follow successive turns from the center to the rim to compare cycles.'],
 ['Ribbon','Look for changes in the width of the band. Raise FILL for a denser surface.'],
 ['Drums','Send kick to X, snare to Y and hi-hat to Z. Each hit animates a separate ring.']]
 return '<h2>Eight ways to see a signal</h2><p>The first seven clips use the same test signals at 160, 240 and 80 Hz with a 25 ms window. Each loop lasts four seconds at @@PREVIEW_FPS@@ fps. Press Play on Drums to hear the beat.</p><div class="sc-grid scopeGrid">'+items.map(([name,body],i)=>scopeCard(i===7?'Kit':'Scope'+i,name,body)).join('')+'</div>'+(includePatch?'<h2>Drum visuals · two views of one beat</h2><p><a class="accent" href="#drum-visuals">Open the audio tutorial ↗</a> · Leave X, Y and Z empty. The 120 BPM rhythm drives both the image and three Vult drum voices. Install the linked modules, choose your device in Audio 2 and press Shift+1 to find RUN and RST. Press RUN to start.</p>'+libraryLinks(scope.patch)+'<div class="sc-grid scopeGrid">'+scopeCard('BloomKit','Distance Field × Noise','Kick expands the flower. Snare twists its petals. Each hat brings a flash of noise through Blend.')+'<div><h3>Follow the envelopes</h3><p>Patch X ENV to A SIZE XY and Y ENV to TWIST. Run RINGS through Color Ramp into Blend A. Feed Noise into B and connect Z ENV to MIX CV. Choose Screen to let the noise brighten the petals.</p><p>Disconnect Z ENV and lower MIX to isolate the flower. Reconnect it and reduce CV depth for quieter hats.</p><button class="cta" onclick="download(\'DrumKit\')">Download Drum Visuals with audio ↓</button></div></div>':'')
}
function motion(k,m){
 const source=db[m.demoSource||k],url=source.demoClip||source.clip||source.studies?.[0].clip
 const pair=k==='Grade'||k==='ChannelSplit'
 const notes={
  Media:'Two Noise sources meet inside a mushroom mask. CRT SIM feeds Feedback, with Pixelate in the return path. Download this sample and load it into the empty Media patch.',
  FormatMaster:'Pattern at 480 × 270 and 24 fps. The master sets the canvas for the whole patch.',
  Recorder:'This is the input to the recorder. Recording stays off when you open the patch.',
  Monitor:'The rings move outward or inward as you change the sign of SPEED on Pattern.',
  ColorRamp:'Sweep RAMP OFFSET between −32% and +32%. The two color inputs stay fixed.',
  Coordinates:'Sweep the horizontal offset between −33% and +33%. Track the dark center of the radial output.',
  TransferFunction:'Sweep AMOUNT from 7 to 1 and back. Count the bands as they disappear and return.',
  FieldOscillator:'Move PHASE through one cycle to push the rings across the radial ramp.',
  ColorSynth:'Sweep PHASE on the upstream Field Oscillator through one cycle. The RGB stripes move together.',
  Fractal:'One orbit around a Mandelbulb. The example patch moves more slowly.',
  DistanceField3D:'A cylinder cuts through a box. Look for the inside wall as the opening turns away.',
  FastBlur:'This radius sweep uses a centered kernel from 0 to 40 px and back. The patch starts at 16 px with an angled kernel.',
  Filter:'For motion, set Pattern SPEED to 0.33 Hz. Watch Sobel trace the moving edges.',
  SdfBoolean:'Sweep A POS X on the lower Distance Field from −28% to +28%. The cap slides over the fixed stem before the union.',
  ChannelSplit:'Left · blue channel. Right · red channel. Both show the same instant.',
  Grade:'Left · original rings. Right · hue rotated by 135°.',
  LumaProbe:'A horizontal cut through the moving rings becomes a waveform. The brightness at the probe controls the trace color.',
  LumaDrive:'Only blue passes through VCV 8vert. Compare the rebuilt image with the source below.',
  Feedback:'Mushroom · Pixelate processes the previous frame on each pass. The fresh CRT SIM picture enters the loop separately.',
  BrokenFM:'Follow the bends in the scan lines as the Voronoi cells move.',
  GridRot:'Look for blocks that hold an earlier frame while the rings keep moving.',
  BucketRot:'Follow the edges of the rings as the delay shifts successive rows.',
  CrtSim:'Watch the trace fade as the moving beam draws the next curve.',
  TimeField:'Two linear scans · Lighten'
 }
 return `<figure class="motion${pair?' pair':''}"><video aria-label="${E(m.name)} example" controls loop muted playsinline preload="metadata" ${m.demoPoster?'poster="'+m.demoPoster+'"':''} src="${url}"></video><figcaption><span class="label">▶ ${E(m.name)} · ${k==='TimeField'?8:['LumaProbe','LumaDrive'].includes(k)?4:3} seconds · @@PREVIEW_FPS@@ fps</span>${E(notes[k]||'')}${k==='Media'?' <a class="accent" href="'+url+'" download="Signal Cult - Mushroom.webm">Download Mushroom.webm ↓</a>':''}</figcaption></figure>`
}
function volumeStudies(m){
 if(!m.studies)return ''
 const fractal=current==='Fractal'
 const tips=fractal?[
 'Change POWER for more lobes. Raise ITER for finer ridges.',
 'FOLD sets the reflecting planes. RADIUS controls the inner sphere inversion.',
 'SCALE changes the spacing of the repeating square tunnels.',
 'Try SCALE at 3 and turn PHASE to skew the smaller tetrahedra.',
 'Sweep JULIA X slowly. MUTATE blends the seed back toward the sample position.',
 'JULIA W changes the scalar part of the four-dimensional seed.',
 'Reduce FOLD to pack more repeating cells into the sphere.',
 'Change SCALE in small steps and watch the openings split.',
 'PHASE rotates the folds before the next reflection.',
 'This box-fold variation reflects only X and Y. Try a low camera pitch.'
 ]:[
 'Match the three dimensions for a sphere or stretch one for an ellipsoid.',
 'Use EXPAND to soften the outside corners of a box.',
 'Stretch TUBE Y to thicken the ring vertically.',
 'A useful cutter. Rotate it around X or Z to drill through another solid.',
 'Change HEIGHT to lengthen the rounded ends along with the body.',
 'Use a negative Y position to lower the base.',
 'Compare its eight flat faces with a sphere using NORM.',
 'Six side faces meet a flat top and bottom.',
 'Cut off the apex with B set to Box and A minus B.',
 'Interlock two links by rotating B around Y and shifting it up.',
 'Union several arms with one primitive. Try SHELL for hollow arms.',
 'Reduce EXTRUDE for a thin badge or increase it to make a column.',
 'Add a small outer offset with EXPAND to round the edge.',
 'Rotate around Z and combine with a box to create a roof.',
 'A periodic surface clipped to a sphere. EXPAND changes the thickness of the walls.'
 ]
 return `<section class="gallery sc-guide"><h2>${fractal?'Ten fractal families':'Fifteen solid shapes'}</h2>
 <p>Play a three-second orbit to inspect each surface. The camera makes one turn while pitch and palette phase vary. ${fractal?'Distance is adjusted for framing. Controls depend on the formula.':'Each clip isolates A. The example patch below combines two shapes.'}</p>
 ${visualGrid(m.studies.map((item,i)=>({...item,src:item.clip,note:tips[i]})))}
 ${volumeComparisons(m,fractal)}
 ${fractal?`<h2 data-guide="Labyrinth">Ride through the labyrinth</h2>
 <p>Select Menger Sponge and Labyrinth. Set YAW, PITCH and ROLL to zero. Set FOV to 76° and RATE to 0.02 Hz. The camera follows a closed route through 24 junctions. It looks ahead and carries its orientation through vertical shafts. DISTANCE adjusts corridor width. Keep TARGET offsets small to stay clear of walls.</p>
 <div class="motion"><video controls loop muted playsinline preload="none" poster="${m.labyrinth.poster}" src="${m.labyrinth.clip}" aria-label="Labyrinth"></video><p>The Architecture of Silence · 12 seconds · @@PREVIEW_FPS@@ fps. Two slow LFOs steer the view. The voices change the lighting. For a sixteen-bar circuit at 76 BPM set RATE to 0.01979 Hz.</p></div>`:''}
 </section>`
}


function gallery(m){
 if(!m.gallery)return ''
 if(current==='Pattern')return '<section class="gallery sc-guide"><h2>Patterns</h2><p>Frequency 8 · Speed 0 Hz · Hue 43.2°. At phase zero, Stripes run vertically. Grid multiplies horizontal and vertical waves.</p>'+samples(m.gallery)+'</section>'
 if(['TimeField','Filter','Composite','Coordinates','Feedback','SdfBoolean'].includes(current)){
 const [title,description,caption]={
 Feedback:['Mask comparison','Follow the same moving grid over 32 frames. Compare the outer edge of the circle with the unmasked image. Each run uses 90% mix, 3.15° rotation and 1.015× zoom.','Separate mask test · moving grid inside a circular feedback mask'],
 SdfBoolean:['Compare eight operations','Every image uses a circle on A and a square on B. Morph is halfway between them. The smooth operations use 22% smoothing. Compare the joint where the outlines meet.'],
 TimeField:['Two paths through time','One VCV LFO sends TRI to both SPEED inputs and SAW to both HUE inputs. The lower Pattern inverts both modulations. The two Time Fields scan 16 frames at 146.52° with 52.3% feedback. Blend uses Lighten to keep the brighter value in each color channel.','Two linear scans · Lighten'],
 Filter:['Filter kernels','Compare seven kernels at a radius of 3 pixels using the same rings as input.','Directional blur rotating at a radius of 20 pixels'],
 Composite:['Carrier comparison','Both systems process identical rings. The final example exaggerates chroma delay, leakage and jitter.','PAL with increased leakage, drift and jitter'],
 Coordinates:['Four independent fields','Connect X, Y, radial distance and angle to Pixelate FLD A, B, C and D. Keep the same rings at IN. On BLOCK X choose Add, unipolar and 10% depth. Change only Source to compare the four maps.','']
 }[current]
 return `<section class="gallery sc-guide"><h2>${title}</h2><p>${description}</p>${m.clip&&current!=='TimeField'?'<figure><video controls loop muted playsinline preload="none" style="width:100%;max-width:640px" poster="'+(current==='Feedback'?m.gallery[0].images[0]:m.output)+'" src="'+m.clip+'"></video><figcaption>'+caption+' · WebM VP9 · @@PREVIEW_FPS@@ fps · '+(current==='Feedback'?'3':'2')+' seconds</figcaption></figure>':''}${current==='TimeField'?'<h3>Follow each row</h3><p>Compare the four pictures at the same instant. The upper path offsets red by +1 and green by −1. The lower path offsets red by −1 and blue by +1.</p>':''}${current==='TimeField'?samples(m.gallery.slice(0,4))+'<h3>Compare scan shapes</h3><p>These tests use one frozen buffer of 16 frames. The last example shifts red and blue in opposite directions.</p>'+samples(m.gallery.slice(4)):current==='SdfBoolean'?fieldOperations():samples(m.gallery)}
 </section>`
 }
 if(current==='Warp'||current==='DistanceTransform'){
 const warp=current==='Warp'
 const notes=warp?['Brightness shifts the image along ANGLE.','Two maps drive X and Y.','Red and green split the axes.','Push away from the center.','Rotate around the center.','Oscillate with distance.','Magnify or compress.','Move across contours.','Move along contours.','Resample the field at each step.']:['Mid-gray marks the boundary.','Distance toward the interior.','Distance into the background.','Highlight the threshold crossing.','Horizontal outward direction.','Vertical outward direction.']
 return `<section class="gallery sc-guide"><h2>${warp?'Warp modes':'Distance outputs'}</h2><p>${warp?'The same Pattern rings, Voronoi COLOR and grayscale maps drive this gallery. Both amounts are 18%, with Clamp borders and full wet mix.':'All six outputs use the same six-point star at a range of 64 pixels.'} Select an image to enlarge it.</p>${samples(m.gallery,notes)}
 </section>`
 }
 if(current==='Pixelate'||current==='TransferFunction'){
 return `<section class="gallery sc-guide"><h2>${current==='Pixelate'?'Block geometry':'Transfer functions'}</h2><p>${current==='Pixelate'?'The last example drives block width with a horizontal ramp at 25% bipolar depth.':'The same input and amount are used throughout. Curve starts with a straight line.'}</p>${samples(m.gallery)}
 </section>`
 }
 if(current==='Blend'||current==='BlendPlus'){
 const hints=['Fades from A toward B.','Adds channel values and clips highlights.','Darkens the base. White in B leaves A unchanged.','Brightens the base. Black in B leaves A unchanged.','Uses A to decide which channels lighten or darken.','Gently changes contrast according to B.','Keeps the lower value in each channel.','Keeps the higher value in each channel.','Shows absolute differences between channels.','Softens differences around the midtones.','Uses B to decide which channels lighten or darken.']
 return `<section class="gallery sc-guide"><h2>Blend modes</h2><p>${current==='Blend'?'Patch A and B as shown. Set MIX to 75%.':'For this separate comparison, use source A on Layer 1 at 100% in Normal mode. Use B on Layer 2 at 75% and change its mode. Route both to MSTR at 100%.'} Both sources are opaque. Leave MASK disconnected. Select a result to enlarge it.</p>
 <div class="sources"><figure><img src="${db.Pattern.output}" alt="Blue rings"><figcaption>A · Pattern / Rings</figcaption></figure><figure><img src="${db.Blend.second}" alt="Multicolored Voronoi cells"><figcaption>B · Procedural Noise / Voronoi / COLOR</figcaption></figure></div>
 ${samples(m.gallery,hints)}
 </section>`
 }
 const hints=["SIZE controls the diameter.", "ASPECT stretches the diagonals.", "ROUND softens corners.", "SIDES sets edge count.", "POINTS sets tip count.", "PETALS sets petal count.", "Try SHELL for an outline.", "Raise EXPONENT for a boxier profile.", "Try ASPECT and ROTATE.", "Use EXPAND to thicken it.", "TURNS sets winding count.", "TEETH sets tooth count.", "STROKE sets thickness and ANGLE sets sweep.", "Set ANGLE to 180° for a semicircle.", "STROKE sets band thickness.", "CORNER rounds the edges. HEIGHT sets the proportions.", "Points 1–3 are vertices.", "TOP and BOTTOM set the two widths.", "START and END position the line. STROKE sets thickness.", "START W and END W set the taper.", "FREQ, AMP and STROKE control the wave.", "OVERLAP opens the lens.", "CUT X moves the hole. CUT RAD sizes it.", "TAPER changes the profile.", "STROKE controls thickness and RADIUS sets the arc.", "RADIUS sets width.", "START and END set direction. SHAFT and HEAD set proportions.", "STROKE sets thickness.", "DOT RAD sets the dot size.", "CTRL bends the line between START and END.", "Move the three centers. RADIUS sizes them and BLEND joins them.", "SYMMETRY sets repetition. POWER and EXPONENT shape the lobes.", "PETALS sets count. PETAL sets reach and CORE fills the center.", "LOBES sets count, ORBIT sets reach and STROKE sets thickness.", "TIP X and TIP Y move the tip.", "LOBES, AMOUNT and PHASE vary the ripples.", "ROUND softens the tips. INNER opens the valleys."]
 const noise=current==='Noise',ports=noise?['OUT','COLOR']:['KEY','GRAD','RINGS','DIST']
 return '<section class="gallery sc-guide"><div class="row"><h2>'+(noise?'Noise types':'Shape library')+'</h2><div class="outputs" role="group" aria-label="Preview output">'+ports.map((p,j)=>'<button aria-pressed="'+(j===0)+'" onclick="outputView(this,'+j+')">'+p+'</button>').join('')+'</div></div><p>'+(noise?'Compare the grayscale field with its color output. FREQ 8, OCTAVES 4, SEED 0, RATE 0 Hz, DISTORT 0.':'KEY shows the filled mask. GRAD shows depth inside the shape. RINGS traces repeated contours. DIST shows signed distance with the boundary at 50% gray, darker inside and lighter outside. SIZE 78%, SOFT 6%, count 5 where applicable, RINGS 6.')+' Select an image to enlarge it.</p>'+samples(m.gallery,noise?[]:hints)+'</section>'
}
function outputView(b,j){
 for(const el of b.parentNode.children)el.setAttribute('aria-pressed',el===b)
 b.closest('.sc-guide').querySelectorAll('.sc-grid img').forEach((el,i)=>el.src=db[current].gallery[i].images[j])
}
function renderChapter(){
if(current==="theia"){theiaGuide();return}
if(Object.hasOwn(streams,current)){streamGuide(current);return}
if(lessonIds.includes(current)){if(current==='sdf')workshop();else if(current==='blacker')vespers();else if(current==='druckkammer')druckkammer();else if(current==='labyrinth')labTutorial();else tutorial(current);return}
if(current==='start'){home();return}
let k=current,i=keys.indexOf(k),m=db[k]
let before=m.demoRef?(k==='DistanceTransform'?'DistanceField':'Pattern'):['Feedback','Warp','Blend','BlendPlus','ChannelSplit','ChannelJoin','Transform','Grade','Key','Curves','BrokenFM','RasterRupture','GridRot','BucketRot'].includes(k)?'Pattern':['Scatter','CrtSim'].includes(k)?'VectorScope':null
const referenceImage=m.demoRef||db[before]?.output
const left=k==='Feedback'?'Internal feedback':db[before]?.name
const right=k==='Feedback'?'Pixelate in the return path':m.name
let result=before&&referenceImage&&m.output?`<figure>${SCManual.comparison({src:m.output,alt:right,original:referenceImage,originalAlt:'Reference '+left,label:'Compare reference with processed image'})}<figcaption>Drag across the picture · ${E(left)} on the left, ${E(right)} on the right.</figcaption></figure>`:m.output?'<figure><img alt="Output from the '+m.name+' example patch" src="'+m.output+'"><figcaption>Example preview · 480 × 270 · Live settings can differ from the default panel above.</figcaption></figure>':''
if(m.groupA)result='<div class="steps"><figure><img alt="Recolored rings" src="'+m.groupA+'"><figcaption>A · Grade</figcaption></figure><figure><img alt="Pixelated star" src="'+m.groupB+'"><figcaption>B · Pixelate</figcaption></figure><figure><img alt="Star over rings" src="'+m.output+'"><figcaption>MSTR · A + B</figcaption></figure></div>'
if(m.blueChannel)result='<div class="twos"><figure><img alt="Red channel" src="'+m.output+'"><figcaption>Red · right monitor</figcaption></figure><figure><img alt="Blue channel" src="'+m.blueChannel+'"><figcaption>Blue · left monitor</figcaption></figure></div>'
view.innerHTML=`<div class="eyebrow">${chapterHeading(i)}</div><div class="row"><h1>${m.name}</h1><button class="cta" onclick="download(current)">Example patch ↓</button></div><p class="lead">${k==='Composite'?E(m.lead).replaceAll('CRT SIM','<a class="accent" href="#CrtSim">CRT SIM</a>'):E(m.lead)}</p>
<p class="quicklinks">${['Fractal','FastBlur','Warp','Blend','Recorder'].includes(k)?'<a href="#labyrinth">Fly through a fractal ↗</a>':''}${Object.entries(tutorials).filter(([,t])=>t.key===k).map(([id,t])=>`<a href="#${id}">Tutorial · ${E(t.title)} ↗</a>`).join('')}${['DistanceField','DistanceTransform','SdfBoolean','Media','Warp','ColorRamp','Blend'].includes(k)?'<a href="#sdf">SDF Workshop · 4 patches ↗</a>':''}<button onclick="document.getElementById('example').scrollIntoView()">Watch the demo ↓</button>

${['Media','FormatMaster','Recorder'].includes(k)?'<a href="#ffmpeg">FFmpeg and ffprobe ↗</a>':''}
${['Pattern','Grade','Feedback','LumaDrive','LumaProbe','Monitor','Recorder','FormatMaster','ChannelSplit','ChannelJoin'].includes(k)?'<a href="#analog-video">Analog video over Rack cables ↗</a>':''}
${['FormatMaster','Recorder'].includes(k)?'<a href="#mp4">From performance to MP4 ↗</a>':''}
</p>
<template data-panel></template>
${k==='FormatMaster'?`<details class="setup"><summary>GPU profiling and playback statistics</summary>
<p>Right-click Format Master, enable profiling, let the patch play and reopen the menu. The readings update about once a second.</p>
<p><b>GPU work.</b> Panel times measure each module’s own GPU work. The second value includes upstream inputs. Frame p95 and p99 show the slow end of recent live frame intervals. Targets estimates allocated render textures in MiB.</p>
<p><b>Media decoding.</b> Decode counts direct uploads, pooled requests and extra allocations across the session. Each Media row identifies the current RGB, 420 or P010 path. Decoded fps counts completed reads, including prefetch. Uploaded fps counts new primary pictures sent to the GPU. Skipped/s counts pictures published between uploads. Pipe ms/frame measures average read time including waits.</p>
<p><b>Comparing performance.</b> Graph fps can stay high while the same picture repeats. Compare Specialize Preview, Blend and Grade or Paired FM scan one at a time. These switches apply across the session and can affect export. Leave them off for the standard shader path.</p></details>`+'<p>Right-click the active master and open Video cable appearance to choose Native Rack, Signal markers or Digital spiral. See the guide above for the sleeve markings.</p>'+'<div class="issue"><b>Missing markings?</b>Look for “Active in this patch” on Format Master. Bypassing the active master or removing it can hand control to another master. Wireworks draws bundled cables itself. Release the bundle to see the sleeves again. If moving dashes cover the spiral, turn off Animate cable directions in Clarity.</div>':''}
${hasVideoField(m)?'<div class="note"><b>Video field controls</b> '+Object.keys(m.cv).filter(id=>!({VectorScope:[...Array.from({length:17},(_,j)=>j),22,23,24,25,26,27],Noise:[2,6,15],DistanceField:[5,53],InterferenceField:[2,12,13],ColorSynth:[7],FieldOscillator:[2,4],Fractal:[26,44],DistanceField3D:[26,44],FastBlur:[3],Pixelate:[5],TimeField:[11]}[k]||[]).includes(Number(id.slice(1)))).map(id=>E(m.ref[id][2])).join(' · ')+'</div>':''}${visualGuides(k,m)}<h2 id="example">Example patch</h2>${libraryLinks(m.patch)}${motion(k,m)}${converterViews(k)}<div class="${result?'preview':''}">${result}<div class="lab"><div class="eyebrow">Try it</div><h3>${E(m.lab[0])}</h3>${E(m.lab[1])}</div></div>


${k==='TimeField'?tidalMemory():''}
<h2>Patch by cable</h2>${k==='TimeField'?'<figure><img style="width:100%" src="'+m.wiring+'" alt="Two rows of Pattern and Time Field connected to Blend and Monitor, modulated by a single VCV LFO"><figcaption>Requires VCV LFO from the Fundamental plugin. If playback slows down, set Format Master to Free at 480 × 270. Keep 24 fps.</figcaption></figure>':''}
${SCManual.settingsRow(k==='SdfBoolean'
  ? [['Format','Follows the input']]
  : [['Format Master',k==='TimeField'?'1920 × 1080':'480 × 270'],['Frame rate','24 fps']])}
<p>${k=='Media'?'Load a local file after opening the patch.':k=='Recorder'?'Choose your folder before starting. Recording is off when the patch opens.':'Select a module name to open its guide.'}</p>
${k==='ChannelJoin'?'<figure><img style="width:100%" src="'+m.channelPatch+'" alt="Pattern connected to Split, four channel cables crossing into Join and the result on Monitor"><figcaption>Follow the channel cables from Split to Join. Each has one narrow white ring. Red and blue cross in this example. The output from Join carries the complete image, identified by two wide rings.</figcaption></figure>':''}
${route(m)}<div class="issue"><b>${E(m.help[0])}</b>${E(m.help[1])}</div>
${factory(m)}
<details><summary>Controls &amp; sockets · ${Object.keys(m.ref).length-Object.keys(m.cv).length} entries</summary><p>⌖ locates a control. CV IN locates its jack. ${SCManual.helpButton("sockets")}</p>
<label>Show <select id="refmode" onchange="reference($('#filter').value)"><option value="all">All entries</option><option value="cv">Controls with CV</option><option value="manual">Controls without CV</option><option value="ports">Other inputs and outputs</option></select></label>
<input type="search" placeholder="Find a name, socket or mode" id="filter" aria-label="Filter this module" oninput="reference(this.value)"><div class="ref"></div></details>
`
reference()
}

// Keep the original chapter IDs and deep links. The kit owns the panel tour.
view.className='video-content'
const pages=SC_MANUAL_CONFIG.pages
// Insert the panel tours after Quick start, before the standalone guides.
const guides=pages.splice(1)
SCManual.registerPageHook('analog-video',()=>{
 const rate=document.getElementById('analog-rate')
 const clock=document.getElementById('analog-clock')
 const update=()=>{
  const hz=Number(rate.value)
  clock.textContent=(hz/1296).toFixed(2)+' scans/s · '+(1296000/hz).toFixed(2)+' ms per scan · '+(48000/hz).toFixed(2)+' ms per line'
 }
 rate.onchange=update
 update()
})
// Bounds in the 270 × 380 Rack panel. Keep both rails clear of the readouts.
const formatFields=[
 [10,48,249,26],[11,93,149,26],[164,93,95,26],
 [11,138,149,26],[164,138,95,26],[11,167,176,26],[191,167,68,26],
 [11,196,149,26],[164,196,95,26],[11,225,248,26],
 [10,286,73,55],[11,254,248,25]
]
SCManual.registerStateHook(({page,state,reason})=>{
 if(page?.id!=='FormatMaster'||reason!=='select')return
 const [x,y,w,h]=formatFields[state.point]
 for(const marks of document.querySelectorAll('.rail-wrap .marks')){
  let frame=marks.querySelector('.format-field')
  if(!frame){
   frame=document.createElement('span')
   frame.className='format-field'
   marks.append(frame)
  }
  frame.style.cssText='left:'+100*x/page.w+'%;top:'+100*y/page.h+'%;width:'+100*w/page.w+'%;height:'+100*h/page.h+'%'
 }
})
// A display is a field, not a knob. Keep its text inside the selection border.
// Keys are one-based panel tour numbers. Coordinates use Rack panel pixels.
const displayBounds={
 Media:{1:[12,60,216,25]},
 Monitor:{2:[116,294,111,25],3:[237,294,111,25]},
 Recorder:{1:[12,56,156,111],2:[12,178,156,25],4:[49,234,86,26]},
 VideoSend:{2:[12,60,156,25],3:[12,96,156,157]},
 VideoReceive:{1:[12,60,156,25],2:[12,96,156,157]},
 LumaDrive:{1:[12,60,102,25],2:[126,60,102,25]},
 ChannelJoin:{1:[12,253,96,25]},
 ReactionDiffusion:{23:[151,303,58,24]},
 TileSampler:{13:[99,241,162,25]},
 FlowField:{13:[104,241,152,25]},
 Warp:{4:[12,224,165,25],10:[183,224,165,25]},
 TimeField:{5:[12,229,165,25]},
 Composite:{1:[12,229,336,25]},
 Curves:{1:[12,51,160,25]},
}
function tourPoints(id,m){
 if(id==='FormatMaster')return {pinMode:'rail',points:m.pins.map((pt,i)=>{
  const [x,y,w,h]=formatFields[i]
  return [x+w/2<m.size[0]/2?x:x+w,y+h/2,pt[2],pt[3]]
 })}
 const bounds=displayBounds[id]
 if(!bounds)return {points:m.pins}
 return {pinMode:'rect',points:m.pins.map((pt,i)=>bounds[i+1]?[...bounds[i+1],...pt.slice(2)]:pt)}
}
for(const [i,id] of keys.entries()){
 const m=panels[id]
 pages.push({id,name:m.name,group:panels[keys[i-1]]?.group===m.group?'':m.group,
  image:id,w:m.size[0],h:380,
  // Keep the two columns of knobs together and align the jack row below them.
  markerEdges:['ReactionDiffusion','FlowField','TileSampler','Islands','Relief'].includes(id)
   ? m.pins.map(([x,y])=>y>=300?'bottom':x<m.size[0]/2?'left':'right') : undefined,
  ...tourPoints(id,m),states:m.states,keywords:searchIndex[id],minPanelWidth:Math.round(m.size[0]*0.9)})
}
pages.push(...guides,{id:'theia',keywords:'windows window capture video send video receive obs studio spout2 recording',name:'Theia and Spout'})
for(const id of lessonIds)pages.push({id,name:lessonTitle(id),keywords:lessonIndex[id],group:id==='sdf'?'Tutorials':''})
SCManual.registerStateHook(({reason})=>{
 if(reason!=='select')return
 const plate=$('#content .plate')
 if(!plate || plate.scrollWidth<=plate.clientWidth)return
 const pin=plate.querySelector('.target.active, .pin.active')
 if(!pin)return
 const box=pin.getBoundingClientRect(),area=plate.getBoundingClientRect()
 if(box.left<area.left||box.right>area.right)plate.scrollLeft+=box.left-area.left+(box.width-area.width)/2
})
// Keep the real Rack still as the fallback. Only the preview rectangle moves.
let playPlate = !matchMedia('(prefers-reduced-motion: reduce)').matches
function updatePlate(state) {
 const format=state.active.states.find(item=>item.id===state.variant)
 const {id,width,height}=format
 const h=width ? Math.min(185,104*height/width) : 0
 const top=h ? 56+h : 46
 const horizontal=301-top<120
 const label=$('#plate-format'),button=$('#plate-play')
 label.textContent=width ? width+' × '+height+' · '+(horizontal?'Horizontal':'Vertical')+' label' : 'No input · Full-height label'
 button.hidden=!width
 button.textContent=playPlate?'Pause preview':'Play preview'
 button.onclick=()=>{
  playPlate=!playPlate
  button.textContent=playPlate?'Pause preview':'Play preview'
  document.querySelectorAll('.plate-loop').forEach(v=>playPlate?v.play().catch(()=>{}):v.pause())
 }
 for(const fig of document.querySelectorAll('.figure')){
  const pins=fig.querySelectorAll('.marks .target')
  const positions=[[24,h?48+h/2:68],[horizontal?26:24,(top+301)/2],[82,291],[87,334]]
  pins.forEach((pin,i)=>{
   pin.style.left=100*positions[i][0]/120+'%'
   pin.style.top=100*positions[i][1]/380+'%'
  })
  let clip=fig.querySelector('.plate-loop')
  if(clip?.dataset.format===id)continue
  if(clip){clip.pause();clip.remove()}
  fig.querySelector('.plate-still')?.remove()
  if(!width)continue
  // Show just the recorded display while loading or if autoplay is blocked.
  const still=document.createElement('span')
  still.className='plate-still'
  still.style.backgroundImage='url("'+state.assets['Plate-still-'+id]+'")'
  still.style.clipPath='inset('+100*48/380+'% '+100*8/120+'% '+100*(380-48-h)/380+'%)'
  fig.querySelector('.marks').before(still)
  clip=document.createElement('video')
  clip.className='plate-loop'
  clip.dataset.format=id
  clip.setAttribute('aria-label','Pattern rings in the '+format.label+' Plate preview')
  clip.muted=true
  clip.loop=true
  clip.playsInline=true
  clip.style.height=100*h/380+'%'
  clip.src=state.assets['Plate-clip-'+id]
  clip.onplaying=()=>{clip.hidden=false}
  clip.hidden=true
  fig.querySelector('.marks').before(clip)
  if(playPlate)clip.play().catch(()=>{})
 }
}
SCManual.registerStateHook(({page,state,reason})=>{
 if(page?.id!=='Plate'||!['page','variant','zoom'].includes(reason))return
 updatePlate(state)
 if(reason==='zoom')$('body > dialog').addEventListener('close',()=>{
  const clip=$('#large .plate-loop')
  if(clip){clip.pause();clip.remove()}
 },{once:true})
})
const anchors=['locks','cv','fields','rings']
for(const id of anchors)pages.push({id,name:'Quick start & CV',hiddenInNav:true})
for(const p of pages.filter(p=>!p.body))SCManual.registerPageHook(p.id,({path})=>{
 current=anchors.includes(p.id)?'start':p.id
 const article=$('#content')
 if(p.id==='FormatMaster'){
  const tour=article.querySelector('.tour')
  tour.classList.add('format-tour')
 }
 article.append(view)
 renderChapter()
 const guide=view.querySelector('.sc-guide,.sc-grid')
 if(guide && panels[current]){
  const links=[['Visual guide',guide]]
  for(const heading of view.querySelectorAll('[data-guide]')){
   links.push([heading.dataset.guide,heading])
  }
  view.querySelector('.lead')?.after(SCManual.guideLinks(links))
 }
 const heading=view.querySelector('h1')
 if(heading){article.querySelector('h1').innerHTML=heading.innerHTML;heading.remove()}
 view.querySelector(':scope > .eyebrow')?.remove()
 const slot=view.querySelector('[data-panel]')
 if(slot){
  const intro=document.createElement('div')
  intro.className='video-content'
  while(view.firstChild!==slot)intro.append(view.firstChild)
  slot.remove()
  article.querySelector('.tools').before(intro)
 }
 // A shared walkthrough can be bookmarked on any participating module.
 if(['tidal','molten','cellular','quarter','sockets','cables','sharing','example-patches'].includes(path[0])){
  article.querySelector('[data-help="'+path[0]+'"]')?.click()
 }
 if(anchors.includes(p.id))requestAnimationFrame(()=>document.getElementById(p.id)?.scrollIntoView())
})
