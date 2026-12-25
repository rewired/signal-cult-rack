const $=s=>document.querySelector(s), all=s=>Array.from(document.querySelectorAll(s)), num=i=>String(i+1).padStart(2,'0')
const spots=[
[144,76,290,116,'Response curve','Drag right in the graph to raise the cutoff. Drag up to increase resonance.','Hold Shift for fine adjustments.','plot'],
[354,9,80,24,'Browse','Click the magnifying glass in the header to browse filters. The arrows step through types in numerical order.','Each selection in the browser takes effect immediately.','browser'],
[330,49,110,22,'Hz / Note','Click to switch between frequency and the nearest note with its offset in cents.','For a chord, click a voice dot first.','notes'],
[139,48,190,24,'Status & voices','The header shows the type number and family. The row below it shows the cutoff and voice selection. The divider shows spectrum colors and live values. Colored dots appear when several voices are active.','Double-click a dot for visual solo. Double-click SUM to show all voices again.','voices'],
[5,310,144,43,'IN L / R','Patch a mono signal into IN L at the bottom left. When IN R is empty, the left signal feeds both sides. For stereo, connect the right channel to the adjacent IN R jack.','Use polyphonic CV to spread a mono signal across multiple voices.','start'],
[89,47,36,36,'TYPE','Drag to select one of 81 filters. Click to open the browser.','TYPE CV starts at zero depth. Raise Influence to step through models. At +100%, each volt advances eight positions, limited to the last type.','lab'],
[5,84,124,37,'CUTOFF','Sets the cutoff frequency or tuning. With NOTE connected, use it to transpose incoming notes.','The outer ring starts at 1 V/octave.','notes'],
[5,121,124,37,'RES','Emphasizes frequencies near the cutoff. On resonators, feedback affects how long the sound rings out.','Try Modern LP 24 and slowly raise RES.','plot'],
[5,158,124,37,'DRIVE','Pushes the signal harder into the filter. Distortion depends on the model and the input level.','Compare the models in the Feedback drive group.','lab'],
[5,195,124,37,'SHAPE','The second line names the active target. A dimmed label means this control is inactive.','On Variable LP / Notch / HP, sweep continuously between the three responses.','lab'],
[5,232,124,37,'DETAIL','The second model-specific control sets the Y axis on Vowel XY and the decay time on Modal Resonator.','Try two LFOs at different rates on the two axes of Vowel XY.','lab'],
[5,269,124,37,'MIX','Blends linearly from the original signal at 0% to the filtered signal at 100%.','The response curve includes MIX.','plot'],
[5,47,83,36,'CV & outer rings','Each CV jack modulates the knob to its right. Drag the outer ring to set depth and direction. Ctrl + right-click or Ctrl + Shift + right-click a colored dot to toggle one voice. Ctrl + Alt + right-click to invert visibility for all voices.','Voice visibility affects only the display.','voices'],
[153,310,72,43,'NOTE','Connect the V/OCT output of MIDI-CV here. NOTE tracks pitch at 1 V/octave.','At the default CUTOFF and without extra cutoff CV, 0 V sets a nominal C4 (261.63 Hz).','notes'],
[225,310,72,43,'GATE','The gate opens at 1 V and closes below 0.1 V. With no cable it stays high. Lowpass Gate, Envelope Gate, Combined Gate and Spectral Freeze handle it directly. With NOTE patched, other models gate the filter input, leaving the dry signal and ringing tails audible.','Karplus-Strong generates its own pluck when the audio inputs are empty.','notes'],
[301,310,143,43,'OUT L / R','Both outputs follow the widest input, including CV, from 1 to 16 voices. Each voice is limited to ±12 V. With IN R empty, both jacks carry the left result except in Stereo Orbit, which spreads a mono input across both outputs. Voice visibility only affects the display.','Use VCV Sum to combine voices and adjust the level.','voices']]
const pages=SC_MANUAL_CONFIG.pages
const tour=pages.find(p=>p.id==='tour')
tour.points=spots.map(([x,y,w,h,title,body,tip,link])=>[
 x,y,w,h,title,body+'<br><br>'+tip+' <a href="#'+link+'">'+pages.find(p=>p.id===link).name+' →</a>'
])
SCManual.registerPageHook('tour',()=>{
 const controls=document.createElement('div')
 controls.className='group'
 controls.innerHTML='<button id="prev">← Back</button><button id="next">Next →</button>'
 $('.plate').append(controls)
 const step=delta=>$('.item[data-index="'+((SCManual.getState().point+delta+spots.length)%spots.length)+'"]').click()
 $('#prev').onclick=()=>step(-1)
 $('#next').onclick=()=>step(1)
})
const hints=[
'LP rolls off highs, HP removes lows and BP passes a band. Compare LP12 and LP24 with the same cutoff sweep.',
'Higher numbers give steeper slopes. Listen for the highs that remain above the cutoff.',
'Raise the cutoff slowly. Steeper slopes remove more of the fundamental below the cutoff.',
'Sweep CUTOFF through noise. Play the band that stands out like a melody.',
'A notch removes a band of frequencies. Sweep it slowly through a harmonically rich chord.',
'Bands sets the number of bands. Spread sets their spacing. On Dual Cut, Width sets the width of the passband.',
'Stages changes the number of stages. Reduce Wet or MIX to blend the phase-shifted signal with the original.',
'Move the formants with SHAPE. On Vowel XY, DETAIL moves the second axis. Try two slow LFOs.',
'Use these models for precise adjustments. On BP and Notch, Width controls the size of the affected band.',
'Compare feedback saturation. In Rack, gradually increase RES and DRIVE and listen to the peaks.',
'Damping shortens the ringing of a comb filter. On Sample & Hold, SHAPE selects the filter position and Jitter varies the sampling interval.',
'Compare the low-pass models on a bass line with high resonance. Listen for how much of the fundamental remains.',
'Raise DRIVE on the Driven models. On Variable LP / Notch / HP, SHAPE sweeps from low-pass through notch to high-pass.',
'GATE opens at 1 V. SHAPE controls decay. Compare brightness and volume after each pulse.',
'These models approximate the sound of circuits without calibration against hardware.',
'Short impulses excite the resonator. Play it with NOTE and listen to the decay.',
'Try shallow modulation on SHAPE and DETAIL.']
const extras=[
'SHAPE sweeps from low-pass to high-pass. DETAIL sets saturation.',
'CMOS Buzz draws on the filter in the EDP Wasp synthesizer of the late 1970s. It used digital CMOS inverters as analog amplifiers. SHAPE sweeps from low-pass to high-pass. <br><b>Try it in Rack</b><br>Raise RES and turn DETAIL (Bias) away from center to make the saturation asymmetric. Listen for a raspy edge as you sweep CUTOFF.',
'SHAPE sweeps through band-pass to high-pass. DETAIL adjusts the nonlinearity.',
'SHAPE adjusts dispersion in the feedback path. DETAIL controls damping.',
'Material spreads eight partials apart. Decay extends the ringing.',
'Damping softens the string. Pluck sets the internal excitation strength when the audio inputs are empty.',
'Shift sets the direction and amount of frequency shift. Delay sets the delay time.',
'With GATE unpatched, SHAPE freezes the spectrum above 75%. A connected gate takes over. Tilt changes the spectral balance.',
'Follow sets the direction and depth of envelope modulation. Release sets the return time.',
'Chaos sets modulation depth and Speed sets the rate.',
'Spread controls resonance spacing. Balance weights the branches.',
'SHAPE blends between lower and upper sidebands. Shift sets the frequency offset.',
'SHAPE moves from left to right and DETAIL moves from top to bottom. The upper corners are low-pass and band-pass. The lower corners are notch and high-pass. Patch two slow LFOs to trace a path between them.',
'SHAPE separates two resonances by up to four octaves around CUTOFF. DETAIL moves the emphasis from the lower to the upper peak. Raise RES to narrow both peaks.',
'Patch IN L and listen to both outputs. SHAPE separates the left and right phase filters. DETAIL changes the phase offset. Start at half MIX to hear the moving notches. At full MIX the magnitude curve is flat.',
'SHAPE tilts the spectrum around CUTOFF. Turn left for more bass and right for more treble. The midpoint is flat. DETAIL widens the transition and RES sharpens its edges.',
'SHAPE blends between two feedback taps tuned an octave apart. DETAIL detunes them in opposite directions. Start at center and increase RES for a ringing tail.',
'SHAPE moves three resonances through a vowel cycle. DETAIL adjusts their spacing. Try a slow sweep on a sustained saw wave with RES above halfway.',
'SHAPE raises the threshold for each frequency bin. RES makes the gate more selective away from CUTOFF. DETAIL sets the release from 10 ms to 1 s. The wet signal is delayed by 512 samples. Start fully wet. A quiet test impulse can leave the curve blank.',
'SHAPE rotates the feedback between two bands. DETAIL adds saturation to the feedback and RES sets its strength. Raise RES before sweeping SHAPE.',
'The input envelope tilts the spectrum around CUTOFF. SHAPE sets sensitivity and DETAIL sets release from 15 ms to 1 s. Listen for a bright attack followed by a darker tail.',
'SHAPE fades in up to nine resonances. DETAIL spreads them up to two octaves on either side of CUTOFF. Raise RES to hear the individual pitches.']
const groups=[...new Set(rows.map(r=>r[1]))]
let sound, labPanel
let mode=7, dryMode=false

function playClip(){
 const playing=!sound.paused
 sound.src=clips[dryMode?rows.length:mode]
 if(playing)sound.play().catch(()=>{})
 $('#dry').classList.toggle('selected',dryMode)
 $('#wet').classList.toggle('selected',!dryMode)
}
function choose(i){
 mode=(Number(i)+rows.length)%rows.length
 const [,g,title,a,b]=rows.find(r=>+r[0]===mode)
 labPanel.select(mode,title)
 $('#response').setAttribute('aria-label','Response curve for '+title+' from 20 Hz to 20 kHz')
 $('#trace').setAttribute('d','M'+curves[mode].map((db,x)=>(20+x)+','+(32-db/50).toFixed(2)).join(' L'))
 $('#family').value=g
 $('#models').replaceChildren()
 for(const [id,group,name] of rows)if(group===g){
  let btn=document.createElement('button')
  btn.textContent=num(+id)+'  '+name
  if(+id===mode)btn.className='selected'
  btn.onclick=()=>choose(id)
  $('#models').append(btn)
 }
 $('#description').innerHTML='<div class="cap">Type '+num(mode)+' / '+g+'</div><h2>'+title+'</h2><p>'+(mode>=71?extras[mode-59]:hints[groups.indexOf(g)]+' '+(extras[mode-59]||''))+'</p><div class="tip">SHAPE &nbsp; <b>'+(a||'–')+'</b><br>DETAIL &nbsp; <b>'+(b||'–')+'</b></div>'
 dryMode=false;playClip()
}

pages.find(p=>p.id==='lab').searchItems=rows.map(([m,g,title,a,b])=>({
 label:num(+m)+' '+title,keywords:[g,a,b,extras[m-59]].join(' '),path:m
}))
SCManual.registerPageHook('lab',({path})=>{
 sound=$('#sound')
 labPanel=filterPanel(choose)
 sound.volume=.45
 $('#dry').onclick=()=>{dryMode=true;playClip()}
 $('#wet').onclick=()=>{dryMode=false;playClip()}
 $('#repeat').onchange=e=>sound.loop=e.target.checked
 groups.forEach(g=>$('#family').add(new Option(g,g)))
 $('#family').onchange=e=>choose(rows.find(r=>r[1]===e.target.value)[0])
 $('#back').onclick=()=>choose(mode-1)
 $('#forward').onclick=()=>choose(mode+1)

 const requested=Number(path[0])
 choose(Number.isInteger(requested)&&requested>=0&&requested<rows.length?requested:mode)
})
