function labTutorial(){
 const film=labyrinth, patch=film.patch, modules=new Map(patch.modules.map(m=>[m.id,m]))
 const names=Object.fromEntries(patch.modules.find(m=>m.model==='Glue').data.labels.map(l=>[l.moduleId,l.text]))
 function source(c){
  const m=modules.get(c.outputModuleId),n=c.outputId
  const jack=m.model==='FormulaOne'?(n?'OUT1':'OUT'):m.model==='Drift'?(n===32?'Clock':('Track '+(1+Math.floor(n/4))+(n%4===1?' gate':' pitch'))):m.model==='SEQ3'?'Row '+'ABC'[n-1]:m.model==='Pulses'?'Top pulse':'OUT'
  return E((names[m.id]||m.model)+' · '+jack)
 }
 const shots=[
 ['Enter the corridor','Look through the square cutouts. A kick tightens the lens while the walls keep sliding past. Listen for the long gaps between hits.'],
 ['Move outside','The camera now circles the Mandelbulb. Follow its silhouette on the kick and its sideways tilt on the snare.'],
 ['Bend the passage','The corridor returns. Row C brings in 40% of the twisted image. Look at a straight edge near a corner.'],
 ['Hit the cube','Watch the front face grow on the kick. The snare twists the object and lights its edges. A three-beat roll crosses the four-beat bar.'],
 ['Leave space','Return to the bulb with no twist in the final mix. The hats pick out highlights between sparse kicks.'],
 ['Pick up speed','The camera is still on the same clock. A denser pattern and 20% twist make the flight feel faster.'],
 ['Break the symmetry','A fifth of the image now comes from the Apollonian field. Look for its repeated circles under the strongest twist.'],
 ['Resolve','The bulb returns. Follow the last drum accents into the release. The final fade ends just before the sequencer wraps.']]
 const times=[0,454,909,1364,1818,2273,2728,3183].map(f=>f/24)
 const stamp=s=>Math.floor(s/60)+':'+String(Math.floor(s%60)).padStart(2,'0')
 const pretty=n=>Number(n.toFixed(3))
 const wires=patch.cables.filter(c=>[501,520,521,610,502,524,503].includes(c.inputModuleId)).map(c=>{
  const m=modules.get(c.inputModuleId),p=c.inputId
  const i=m.model==='Fractal'?p-3:m.model==='Warp'?p-(p===2?2:3):m.model==='Blend'?p-3:p-2
  if(i<0||i>=m.data.cvDepth.length)return ''
  const ref=db[m.model].ref['P'+i], a=m.data,d=a.cvDepth[i],o=a.cvOffset[i],lo=Number(ref[3]),hi=Number(ref[4])
  const at=x=>pretty(lo+(hi-lo)*Math.max(0,Math.min(1,.5+o+d*(x-.5))))
  return `<tr><td>${source(c)}</td><td>${names[m.id]} · ${E(ref[2])}</td><td>${a.cvBipolar[i]?'±5':'0–10'} V</td><td>${pretty(100*d)}% / ${pretty(100*o)}%</td><td>${at(0)} → ${at(1)}</td></tr>`
 }).join('')
 document.title='Fly through a fractal · Signal Cult'
 view.innerHTML=`<style>
 .labguide{max-width:100%;overflow-wrap:anywhere}
 .labguide p,.labguide li{max-width:83ch}
 .labguide .labbar{display:grid;grid-template-columns:repeat(auto-fit,minmax(120px,1fr));gap:16px;margin:18px 0}
 .labguide .labbar span{display:block;background:#292a31;border-radius:4px;overflow:hidden;height:7px;margin-top:8px}
 .labguide .labbar i{display:block;height:100%;background:#ff4865}
 .labguide .labbar output{float:right;font-variant-numeric:tabular-nums}
 .labguide details,.labguide .labbox{background:#202125;border:1px solid #393a41;border-radius:9px;padding:18px;margin:20px 0}
 .labguide summary{cursor:pointer;font-weight:650}
 .labguide .labscroll{overflow:auto;margin:16px 0}
 .labguide table{width:100%;border-collapse:collapse;min-width:630px;font-variant-numeric:tabular-nums}
 .labguide td,.labguide th{text-align:left;padding:9px;border-bottom:1px solid #414248}
 .labguide th{overflow-wrap:normal;word-break:normal}
 .labguide pre{white-space:pre-wrap;overflow-wrap:anywhere;font-size:.94em;color:#ffe4e9}
 .labguide .tiles button{text-align:left;align-content:start}
 .labguide .labbox input{width:100%;accent-color:#ed3654}
 .labguide .labbox svg{width:100%;display:block}
 </style><div class="labguide">
 <div class="eyebrow">Tutorials · ${lessonIds.indexOf('labyrinth')+1} / ${lessonIds.length} · Full track</div>
 <div class="row"><h1>Fly through a fractal</h1><a class="cta" id="labDownload" download="The Architecture of Silence.vcv">Download the Rack patch ↓</a></div>
 <p class="lead">The Architecture of Silence · Build a 192-beat camera move from one clock, four fractal generators and the drum gates you hear. Open the patch alongside the film. Start with the cube in scene four, then trace one kick from the sequencer to the lens.</p>
 <p>Contains fast movement and pulsing light. Start at low volume.</p>
 <figure class="motion"><video id="labFilm" controls playsinline preload="metadata" poster="${film.parts[0]}" aria-label="The Architecture of Silence">
 <source src="${film.clip}" type="video/webm"></video>
 <figcaption>${film.trailer?`${film.trailer} s trailer · starts at ${stamp(film.start)} · full video `: ""}2:31.58 · 24 fps · stereo · Music and recording © 2026 Signal Cult. All rights reserved. Excluded from the software license.</figcaption><div class="quicklinks"><a href="https://youtu.be/${film.youtube}" target="_blank" rel="noopener" onclick="document.querySelector('#labFilm').pause()">Watch on YouTube ↗</a></div></figure>
 <div class="labbox"><b id="labClock"></b><div class="labbar">${['Kick','Snare','Hat','Tom'].map((n,i)=>`<div>${n}<output id="labV${i}"></output><span><i id="labBar${i}"></i></span></div>`).join('')}</div>
 <small id="labLens"></small><p>Pause and scrub to inspect the actual CV sampled at the end of each video frame. These meters show the envelopes sent to the picture. The audio continues through separate mixers. The original recording used a repeating drum pattern with no tom hits. Its meters preserve that take. In the revised patch, Drums plays the full arrangement, including tom fills in scenes 3, 4 and 7. The film and the live drums will differ.</p>
 <div class="quicklinks"><button id="labBack">← One frame</button><button id="labNext">One frame →</button></div></div>
 <h2>Listen for the cuts</h2><p>${film.trailer?'Choose a scene to open its six bars on YouTube. The meters below the trailer show the original recording time.':'Choose any frame to jump to the corresponding six bars.'} The three numbers are the voltages on rows A, B and C of SEQ-3.</p>
 <div class="tiles">${shots.map(([title,text],i)=>`<${film.trailer?`a class="card" href="https://youtu.be/${film.youtube}?t=${Math.floor(times[i])}" target="_blank" rel="noopener" onclick="document.querySelector('#labFilm').pause()"`:`button class="card" data-shot="${i}"`}><img src="${film.parts[i]}" alt=""><div><span class="eyebrow">${no(i)} · ${stamp(times[i])} · bars ${i*6+1}–${i*6+6}</span><h3>${title}</h3><b>${[4,12,20].map(j=>pretty(modules.get(530).params[j+i].value)).join(' / ')} V</b><p>${text}</p></div></${film.trailer?'a':'button'}>`).join('')}</div>
 <h2>1 · Get the same starting point</h2>
 <p>Use VCV Rack on Windows, Signal Cult Video >= 0.7.1 and <a class="accent" href="${audioProject}">Signal Cult Audio · Drift</a> >= 0.0.6. Install the following dependencies before opening the file. Missing Formula One modules will leave cameras and cuts without their timing signals.</p>
 ${libraryLinks({modules:patch.modules.filter(m=>m.plugin!=='SignalCultAudio')})}
 <h3>Find a section in Rack</h3>
 <p>Use <b>GOTO</b> beside Recorder. Hold Shift and press a number with the pointer over the rack. Press Shift+1 to return to the player. The labels come from <b>GLUE</b> and follow their modules. Cyan marks picture sources and effects, yellow marks clock and modulation, and peach marks audio. Reset is yellow.</p>
 <div class="labbar">${['Monitor / RUN','Drums','Drum voices','Drum bus','Scene rows','Corridor','Bulb','Inversion','Cube','Hat / tom'].map((name,i)=>`<div><b>Shift+${(i+1)%10}</b><br>${name}</div>`).join('')}</div>
 <ol><li>Find Audio 2. The patch opens without a selected device. Choose your stereo output before pressing RUN. A silent device does not imply a silent Recorder.</li>
 <li>Find PatchMaster beside <a href="#Monitor">Monitor</a>. Leave RUN off, tap RST and release it. Press RUN once. Both Drifts must stay adjacent, with Follow adjacent Drift enabled on the right. The left one plays drums. The right one supplies melodic voices and the clock for the visuals.</li>
 <li>Stop with RUN. For a clean take, press RST while stopped. RST triggers the top Pulses button and resets SEQ-3. Pulses fans out to both Drifts, the two dividers, the audio sequencer, the beat counter and all four cameras. After automatic stop, turn RUN off and tap RST. Releasing RST arms CHAIN on the FORM page of both Drifts. Leave playback set to ONCE.</li>
 <li>For slower GPUs, change the four internal quality selectors from Ultra to Live. This halves each linear dimension and reduces the number of primary rays to a quarter. Keep the master at 24 fps.</li></ol>
 <h2>2 · Hear one hit and see it twice</h2>
 <p>Trace track 1 of the left Drift. One gate triggers Trummor 2. The same gate enters <b>Kick / snare</b> at Y. The first path makes a sound. The second makes a voltage that lasts long enough to photograph. A 1 ms trigger can fall entirely between two frames spaced 41.67 ms apart.</p>
 <p>For the audio, follow kick, snare VCA, hat and percussion into <b>Drum bus</b> (VCA Mix). Its master is 0.76. The individual controls are 0.86, 0.75, 0.80 and 0.28. The two final mixers L and R receive this bus plus voices and effects. Each feeds both Audio 2 and a Recorder jack. The two delays Delay L and Delay R feed the left and right sides of Plateau, which returns in stereo.</p>
 <p>For the picture, detect a rising edge, set an accumulator to 10 V and subtract a fixed amount every audio sample. For slope r and sample rate f, the next value is max(0, previous − r/f). An early hit restarts the decay. This is a linear ramp. Its duration is 10/r seconds.</p>
 <div class="labscroll"><table><thead><tr><th>Left Drift</th><th>Formula One</th><th>Slope</th><th>Duration</th><th>Frames at 24 fps</th></tr></thead><tbody>
 ${[['1 · Kick','Kick / snare Y → OUT',36],['2 · Snare','Kick / snare Z → OUT1',54],['3 · Hat','Hat / tom Y → OUT',82],['5 · Tom','Hat / tom Z → OUT1',28]].map(([n,p,r])=>`<tr><td>${n}</td><td>${p}</td><td>${r} V/s</td><td>${Math.round(10000/r)} ms</td><td>${(240/r).toFixed(2)}</td></tr>`).join('')}</tbody></table></div>
 <p>Try changing 36 to 18 in <b>Kick / snare</b>. The kick now holds the lens for twice as long. Watch how the next hit interrupts the release. Restore 36 before comparing the recording.</p>

 <h3>Trace a missing tom</h3>
 <p>Press Shift+2. On the FORM page of Drums, check CHAIN ON before you start. With CHAIN OFF the current pattern repeats even as the video advances. Track 5 has hits on steps 29 and 61 in scenes 3, 4 and 7. Both steps fall on beat four of their bars. A 64-step pattern lasts four bars, so the first two bars repeat in a six-bar scene.</p>
 <p>Follow track 5 GATE to Tom and to Z on Hat / tom (Shift+0). The second envelope leaves OUT1 and feeds Corridor TWIST and Bulb YAW. The effect you see depends on which branch the scene mixers select. In scene four the cube fills the frame, so you can hear a tom while its camera destinations are off screen.</p>
 <h2>3 · Count beats once</h2>
 <p>One quarter note lasts 60/76 = 0.789474 s. Multiply by 24 and you get 18.947 frames. Rounding every beat to 19 frames would put the end of 192 beats about 10 frames late. Instead the right Drift sends its clock to both the counter and a ÷24 pulse divider. The latter advances SEQ-3 every six bars. A second divider counts eight sections and resets SEQ-3.</p>
 <p>Count from zero. The first pulse means beat 0. At pulse n, where n starts at 1, the continuous position is <b>b = n − 1 + min(1, elapsed / period)</b>. <b>Beat counter</b> stores the pulse count in v1, elapsed samples in v2 and the last usable interval in v3. It falls back to 60/76 seconds for the first interval or a gap outside 0.15–3 seconds. Clamping the fraction to 1 prevents a stopped clock from generating new beats.</p>
 <p>The main output W for the downstream oscillators is b/96. At beat 72 it reads 0.75 V and at beat 192 it reads 2 V. The other output is a speed signal of 2/period, about 2.533 V at this tempo. When an edge arrives early, the missing fraction max(0, 1 − elapsed/period) is multiplied by one plus the previous correction, capped at 0.9 and added to the next interval’s speed multiplier. A late edge lets the ramp wait at its limit. That distinction matters when you stop halfway through a beat.</p>
 <p>Each of the next four Formula One modules computes N = max(1, round(64a)), where a is the first knob. Phase in cycles is 96W/N. The main output is 5 sin(2πb/N). OUT1 folds it into a triangle using (10/π) asin(sin(2πb/N)). Both span ±5 V. Sine eases into a reversal. The triangle travels at constant speed between corners.</p>
 <div class="labbox"><b>Compare two paths over 48 beats</b>
 <svg id="labGraph" viewBox="0 0 640 174" role="img" aria-label="Two synchronized five volt oscillators and their relative phase"></svg>
 <label>Second period · <output id="labPeriod"></output><input type="range" min="3" max="48" step="1" value="20" id="labN"></label>
 <small>Pink · 32-beat sine. Cyan · variable triangle. Try 32 and 20, then 12. Both waves return to their starting phase when each has completed a whole number of cycles.</small></div>
 <p>From left to right after Beat counter, the four periods are 32, 20, 48 and 12 beats. A scene spans ¾, 1⅕, ½ and 2 cycles respectively. Their least common multiple is 480 beats, longer than the entire piece. Reset aligns the start while the pattern across cuts keeps changing. <b>Cube gate</b> adds a faster three-beat sine for the cube. It returns to the same point in a four-beat bar every 12 beats.</p>
 <h2>4 · Turn three rows into eight shots</h2>
 <p>Find the cyan labels on the four Fractals. <b>Corridor</b> uses Menger Sponge in Labyrinth mode. <b>Bulb</b> uses Mandelbulb in Orbit. The two lower rows contain <b>Inversion</b> (Apollonian) and <b>Cube</b> (Menger Sponge in Orbit).</p>
 <div class="labbox"><pre>Bulb ─────────┐
              ├─ First cut ← A ─┐
Corridor ─────┘                 │
                                ├─ Scene blend ← B → Warp ← C
Inversion ────┐                 │
              ├─ Insert    ─────┘
Cube ─────────┘      ↑
               Cube gate · B &gt; 9 V</pre></div>
 <p>For Normal mode, lerp(X,Y,t) = (1 − t)X + tY. Apply the equation separately to each RGB component of these opaque images. Divide the row voltages by 10 to obtain a, b and c. The first mixer makes lerp(Bulb, Corridor, a). The insert selects Cube only when row B exceeds 9 V. The second mixer fades from the first mixer to that insert by b. Finally c is the wet fraction of Warp.</p>
 <p>Check scene seven. A = 10 V, B = 2 V, C = 7.5 V. The insert selects Inversion. The image entering Warp is therefore 80% Corridor plus 20% Inversion. Warp then mixes 75% of its twisted result with 25% of that same input. Try turning row B step seven to 10 V. Crossing the 9 V threshold changes the source itself.</p>
 <h2>5 · Translate a drum hit into a camera move</h2>
 <p>Use Ctrl + right-click on the destination control and choose <b>CV sets value</b>. Write u = V/10 for a unipolar input, or u = (V + 5)/10 for a bipolar input. A normalized setting is clamp(0.5 + offset + depth × (u − 0.5), 0, 1). Multiply it by the parameter span and add the minimum. Inverted direction makes depth negative. The cable takes priority over the resting knob.</p>
 <p>Cube distance spans 0 to 12. A depth of −1.30/12 and offset of 3.70/12 − 0.5 give <b>distance = 4.35 − 0.13K</b>, where K is the kick envelope in volts. A full hit moves the camera to 3.05. An object near the target then appears about 4.35/3.05 = 1.43 times larger. Distance changes perspective. Compare that with a lens change from a fixed point.</p>
 <p>For Corridor, <b>Lens / roll</b> combines the bass envelope W with kick Y as 4 + 0.6W − 0.4Y. A 0–10 V sweep maps to a field of view of 50.667°–94°. With W = 0 a kick narrows the lens from 68° to 50.667°. Projected size is proportional to 1/tan(FOV/2). The image grows by about 42% without moving the eye through a wall. The other output mixes the 48-beat sine X and snare Z as 0.64X + 0.18Z. With ±5 V mapped to ±25° the snare adds up to 9° of roll.</p>
 <div class="labbox"><label>Simulate a kick · <output id="labKick"></output><input type="range" id="labK" min="0" max="10" value="8" step=".1"></label>
 <p id="labCalc"></p><small>Hold the bass envelope at zero. Compare the lens and distance ratios for the same voltage.</small></div>
 <p>The Bulb moves from 3.15 to 2.52 on a kick. A snare rolls it up to −13°. The tom adds up to 16° of yaw. Inversion pans the opposite way on the kick and twists on the snare. Every hat raises Fresnel by up to 0.48 on all four generators, making grazing edges react without flashing the entire screen.</p>
 <h2>6 · Read the shapes</h2>
 <p>Freeze the Cube shot. Compare the holes through its face with the nested openings in Corridor. The shape rule stays the same while the camera changes sides of the surface. To explore the renderer itself, open one of these illustrated guides.</p>
 <div class="labbox"><a class="accent" href="https://jamie-wong.com/2016/07/15/ray-marching-signed-distance-functions/" target="_blank" rel="noopener">Jamie Wong · Ray Marching and Signed Distance Functions ↗</a><p>Start here for interactive diagrams of distance fields, camera rays, surface normals and combining shapes.</p>
 <a class="accent" href="https://michaelwalczyk.com/blog-ray-marching.html" target="_blank" rel="noopener">Michael Walczyk · Ray Marching ↗</a><p>Follow a shader implementation step by step, from a single sphere to lighting and repeated geometry.</p></div>
 <h3>Cube · remove the middle</h3>
 <p>Start with a solid cube. Divide each axis into thirds. Remove the center and the six face centers. Of 27 small cubes, 20 remain. Repeat three times for 20³ = 8,000 retained cells with side length 1/27 of the original. The ideal self-similar dimension solves 3ᴰ = 20, giving D = ln(20)/ln(3) ≈ 2.727. The renderer evaluates a formula at each sample, so it can draw all those holes without creating 8,000 meshes.</p>
 <p>Fold a point into one cell. Of its absolute coordinates x,y,z take min(max(x,y), max(y,z), max(z,x)). This is the middle of the three numbers. If it lies below one third of the half-width, at least two coordinates are in the middle third. That point lies in a tunnel. Multiply the coordinates by three to repeat the test one level deeper. Divide the next distance estimate by the accumulated scale to return to world units.</p>
 <h3>Bulb · multiply angles</h3>
 <p>Write the current point as radius r, polar angle θ and azimuth φ. Raise the radius to the power p and multiply both angles by p, then convert back to Cartesian coordinates and add the seed. Repeat until escape or the iteration limit. Track stretching with dr ← p rᵖ⁻¹ dr + 1. The exterior estimate is about ½ r ln(r) / dr. Larger stretching makes a smaller safe step. Here the 20-beat sine modulates power and an envelope moves the seed toward a fixed Julia point. Watch the lobes change even when the camera barely turns.</p>
 <h3>Inversion · bring small circles forward</h3>
 <p>The Apollonian branch folds space into a repeating box and scales a vector z by a factor proportional to 1/|z|². That sends radius r toward 1/r. A lower bound on the denominator keeps the center finite. Repeated folds and inversions produce the little circular structures in scene seven. Orbit stripes turn small differences between trajectories into color. The 20% blend leaves the larger corridor readable.</p>

 <h2>7 · Fly through a wall without hitting it</h2>
 <p>The corridor uses the same Menger rule as the cube, repeated in space. Map each coordinate to mod(p + 1, 2) − 1. Each new room is two units from its neighbor. A spherical room of radius 0.72 connects three perpendicular square passages. Their half-width is 0.31 + 0.025 × min(distance, 6). In Labyrinth mode the distance control changes that clearance. The route itself supplies the eye position.</p>
 <p>Let q be the accumulated camera phase in cycles. Compute a = 24 × fract(q), i = floor(a) and u = a − i. The route stores 24 grid points. With cyclic indices, write A, B and C for the preceding, current and next points. The position is</p>
 <pre>P(u) = (1 − u)² A + (1 + 2u(1 − u)) B + u² C</pre>
 <p>The weights sum to two because the room spacing is two. The segment begins at A + B and ends at B + C. Its final tangent 2(C − B) equals the next segment’s initial tangent. That keeps the camera from snapping at a corner. The view looks along the normalized difference P(q + 0.011) − P(q − 0.004), with P evaluated over the wrapped route.</p>
 <p>Project the previous up vector U onto the plane perpendicular to the new unit forward vector F. Normalize U − F(U·F). This carries the frame through vertical shafts where a fixed world-up vector would flip. A small roll correction distributes the remaining mismatch over the whole loop.</p>
 <p>At steady tempo the speed output is 2 × 76/60 V. The corridor rate maps 0–10 V to 0–0.078125 cycles/s. Each beat therefore advances 2 × 0.078125 / 10 = 1/64 of the loop. A full lap takes 64 beats. A scene covers nine of its 24 segments. The phase keeps advancing while another source is on screen.</p>
 <h3>Why a linear zoom can feel too fast</h3>
 <p>For a front-facing feature of size S at distance d, apparent size is proportional to S/d. Moving from 4 to 3 increases size by a third. Moving from 2 to 1 doubles it. For equal perceived magnification per beat use d(b) = d₀ × 2<sup>−b/N</sup>. Every N beats halve the distance, slowing travel in world units. In this patch we instead follow a repeating path, keep clearance from the surface and add short lens accents. That avoids a one-way dive into subpixel detail.</p>
 <h2>8 · Let a snare light up the edges</h2>
 <p>Patch the scene blend into <a href="#Warp">Warp</a> in Twist mode. Its output splits. One copy enters A on the last <a href="#Blend">Blend</a>. A second copy goes through <a href="#FastBlur">Fast Blur</a> into B. Select Screen. For channel values x and y between 0 and 1, Screen = 1 − (1 − x)(1 − y). A dry value of 0.4 and a blurred value of 0.5 give 0.7. Mixing that result at 30% gives 0.49. The source stays sharp under a softer highlight.</p>
 <p><b>Bloom / dispersion</b> takes FM envelope W, snare Y and hat Z. OUT = min(10, W + 0.64Y) feeds the final mix. Its CV range is 10.5–55%. OUT1 = min(10, 0.4W + 0.85Z) controls color separation in Warp. With row C at zero this separation disappears because the dry path wins. The snare also changes blur axis balance. The second pad envelope controls blur radius. Set Blend mix CV depth to zero and offset to −50% to isolate the dry path, then restore both from the table.</p>
 <details><summary>Rebuild the CV wiring · every camera and effect input</summary>
 <p>Match the source label and jack to the names on the rack. Endpoints are raw parameter values at the low and high input voltages. A negative depth means Inverted. Enter its magnitude in Depth. For normalized controls 1 represents 100%.</p>
 <div class="labscroll"><table><thead><tr><th>Source / output</th><th>Destination</th><th>Range</th><th>Depth / offset</th><th>Endpoints</th></tr></thead><tbody>${wires}</tbody></table></div></details>
 <details><summary>Inspect all Formula One programs and their inputs</summary>
 <p>In the patch W, X, Y, Z correspond to inputs 0–3. stim is the time per sample in seconds. v1, v2 and v3 persist across samples. st and st1 detect rising edges independently. The counter stores its correction in the channel buffer. The last expression named out drives the main output.</p>
 ${[540,510,511,512,513,612,613,614,615,616].map(i=>`<h3>${names[i]}</h3><p>${patch.cables.filter(c=>c.inputModuleId===i).sort((a,b)=>a.inputId-b.inputId).map(c=>`${'WXYZ'[c.inputId]} ← ${source(c)}`).join(' · ')} · a = ${modules.get(i).params[0].value}</p><pre>${E(modules.get(i).data.formula)}</pre>`).join('')}</details>
 <h2>9 · Record a complete take</h2>
 <p>In <a href="#FormatMaster">Format Master</a> set Output to 1080p at 24 fps, choose MP4 and Save and render. Confirm the last Blend feeds both Monitor and <a href="#Recorder">Recorder</a>. Start from RUN off. Tap RST, check the green project LED in Format Master, start recording, then press RUN. Count 48 bars. If the sequence wraps, trim the new downbeat at 192 × 60/76 ≈ 151.579 s. This take fades out before that hit. Turn RUN off, reset and save.</p>
 <p>Press REC / STOP to finish the take and wait for Saved. Offline rendering can take longer than the performance. The reference film was captured in a separate Rack session with a fixed ratio of 48,000/24 = 2,000 stereo sample pairs per picture, then encoded as H.264 with AAC audio. This keeps the original tempo even if computing a frame takes longer than its playback time.</p>
 <p>To make a variation, change only the 20-beat period to 16 by setting a to 0.25. Replay scenes two and five and compare the bulb shape at each entrance. Then try moving the snare cable from camera roll to light azimuth. The same rhythm can move the observer or the light.</p></div>`
 $('#labDownload').href='data:application/octet-stream;charset=utf-8,'+encodeURIComponent(rackJSON(patch))
 const v=$('#labFilm')
 const lastFrame=film.trailer?film.trailer*24-1:film.trace.length-1
 let displayed=0
 function showFrame(frame){
  displayed=Math.max(0,Math.min(lastFrame,frame))
  const pos=film.start*24+displayed
  const t=pos/24
  const [b,k,s,h,tom,lens,roll,mix,disp]=film.trace[pos]
  $('#labClock').textContent=`${stamp(t)} · frame ${pos+1} · ${b>=192?'Release':'Beat '+(Math.floor(b)+1)+' / 192'}`
  ;[k,s,h,tom].forEach((value,i)=>{
   $('#labV'+i).textContent=value.toFixed(1)+' V'
   $('#labBar'+i).style.width=value*10+'%'
  })
  $('#labLens').textContent=`Corridor lens ${(50.66667+13*lens/3).toFixed(1)}° · roll ${(5*roll).toFixed(1)}° · Cube distance ${(4.35-.13*k).toFixed(2)} · Screen ${(10.5+4.45*mix).toFixed(1)}% · Warp dispersion ${(2.2+1.28*disp).toFixed(1)}% (before wet mix)`
 }
 // WebM timestamps are rounded to milliseconds. Use the presented frame
 // for both the meters and the step buttons, independently of audio time.
 if(v.requestVideoFrameCallback){
  const draw=(_,meta)=>{
   if(!v.isConnected)return
   showFrame(Math.round(meta.mediaTime*24))
   v.requestVideoFrameCallback(draw)
  }
  v.requestVideoFrameCallback(draw)
 }else{
  v.ontimeupdate=v.onseeked=()=>showFrame(Math.floor(v.currentTime*24))
 }
 showFrame(0)
 view.querySelectorAll('[data-shot]').forEach(btn=>btn.onclick=()=>{
  v.currentTime=times[+btn.dataset.shot]+.002
  v.play().catch(()=>{})
  v.scrollIntoView({block:'center'})
 })
 for(const [id,d] of [['#labBack',-1],['#labNext',1]])$(id).onclick=()=>{
  v.pause()
  showFrame(displayed+d)
  v.currentTime=(displayed+.5)/24
 }
 function graph(){
  const n=+$('#labN').value
  $('#labPeriod').textContent=n+' beats'
  $('#labGraph').innerHTML=[0,12,24,36,48].map(b=>`<path d="M${20+12.5*b} 10v136" stroke="#53545c"/><text x="${20+12.5*b}" y="168" text-anchor="middle" fill="#ccc">${b}</text>`).join('')+
   [32,n].map((p,i)=>`<polyline fill="none" stroke="${i?'#62deda':'#ff516d'}" stroke-width="2.6" points="${Array.from({length:601},(_,j)=>{
    const a=Math.sin(2*Math.PI*j/12.5/p)
    return (20+j)+','+(78-61*(i?2*Math.asin(a)/Math.PI:a))
   }).join(' ')}"/>`).join('')
 }
 $('#labN').oninput=graph;graph()
 function calc(){
  const k=+$('#labK').value,d=4.35-.13*k,f=68-26*k/15,tan=a=>Math.tan(a*Math.PI/360)
  $('#labKick').textContent=k.toFixed(1)+' V'
  $('#labCalc').textContent=`Cube · ${d.toFixed(2)} units → ${(4.35/d).toFixed(2)}× size. Corridor · ${f.toFixed(1)}° → ${(tan(68)/tan(f)).toFixed(2)}× size.`
 }
 $('#labK').oninput=calc;calc()
}

