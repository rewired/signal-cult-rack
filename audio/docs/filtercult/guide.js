const $=s=>document.querySelector(s), all=s=>Array.from(document.querySelectorAll(s)), num=i=>String(i+1).padStart(2,'0')
const spots=[
[190,110,245,98,'Response curve','Drag right for a higher cutoff or up for more resonance.','Hold Shift for fine adjustment.','plot'],
[206,319,24,24,'Models and lists','Open Models or Model lists. Type to filter the results.','Use model or Use list commits the selection.','browser'],
[348,87,93,20,'Hz / Note','Switch between frequency and note name.','Select a voice first to read its tuning.','notes'],
[186,87,160,20,'Voices','Select a voice or SUM.','Double-click a voice to isolate its trace.','voices'],
[5,315,84,38,'IN L / R','Patch audio into IN L for mono. IN R accepts a second channel.','A mono source feeds both outputs.','start'],
[254,319,24,24,'Step editor','Arrange up to 64 steps. Each remembers its model, controls and transition.','Choose Add model to build a phrase.','control'],
[52,62,78,78,'Cutoff','Set the nominal frequency. With NOTE connected this transposes the incoming pitches.','Cutoff CV defaults to 1 V/oct.','notes'],
[64,151,54,54,'Resonance','Emphasize the cutoff or extend the decay of a resonator.','Try Modern LP 24.','plot'],
[27,220,42,42,'Drive','Push the input into saturation.','The effect varies by model.','lab'],
[302,319,24,24,'List on/off','Switch between the active list and the single model.','Read the position above the display.','control'],
[93,269,84,84,'CV inputs','CUT, RES, DRV and MIX receive modulation. Drag a knob centre for Base or its ring for signed Influence.','Patch a slow LFO to CUT. Shift adjusts finely.','plot'],
[113,220,42,42,'Mix','Blend dry at 0% and filtered at 100%.','Try half Mix with phase effects.','lab'],
[5,269,84,42,'NOTE / GATE','NOTE accepts polyphonic 1 V/oct. GATE controls plucks, envelopes and freeze.','Send matching gate and pitch channels.','notes'],
[358,310,86,43,'OUT L / R','Connect both outputs to your stereo mixer.','Start with the monitor level low.','start']
]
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
'Move the formants with A. On Vowel XY, B moves the second axis. Try two slow LFOs.',
'Use these models for precise adjustments. On BP and Notch, Width controls the size of the affected band.',
'Compare feedback saturation. In Rack, gradually increase RES and DRIVE and listen to the peaks.',
'Damping shortens the ringing of a comb filter. On Sample & Hold, A selects the filter position and Jitter varies the sampling interval.',
'Compare the low-pass models on a bass line with high resonance. Listen for how much of the fundamental remains.',
'Raise DRIVE on the Driven models. On Variable LP / Notch / HP, A sweeps from low-pass through notch to high-pass.',
'GATE opens at 1 V. A controls decay. Compare brightness and volume after each pulse.',
'These models approximate the sound of circuits without calibration against hardware.',
'Short impulses excite the resonator. Play it with NOTE and listen to the decay.',
'Try shallow modulation on A and B.']
const extras=[
'A sweeps from low-pass to high-pass. B sets saturation.',
'CMOS Buzz draws on the filter in the EDP Wasp synthesizer of the late 1970s. It used digital CMOS inverters as analog amplifiers. A sweeps from low-pass to high-pass. <br><b>Try it in Rack</b><br>Raise RES and turn B (Bias) away from center to make the saturation asymmetric. Listen for a raspy edge as you sweep CUTOFF.',
'A sweeps through band-pass to high-pass. B adjusts the nonlinearity.',
'A adjusts dispersion in the feedback path. B controls damping.',
'Material spreads eight partials apart. Decay extends the ringing.',
'Damping softens the string. Pluck sets the internal excitation strength when the audio inputs are empty.',
'Shift sets the direction and amount of frequency shift. Delay sets the delay time.',
'With GATE unpatched, A freezes the spectrum above 75%. A connected gate takes over. Tilt changes the spectral balance.',
'Follow sets the direction and depth of envelope modulation. Release sets the return time.',
'Chaos sets modulation depth and Speed sets the rate.',
'Spread controls resonance spacing. Balance weights the branches.',
'A blends between lower and upper sidebands. Shift sets the frequency offset.',
'A moves from left to right and B moves from top to bottom. The upper corners are low-pass and band-pass. The lower corners are notch and high-pass. Patch two slow LFOs to trace a path between them.',
'A separates two resonances by up to four octaves around CUTOFF. B moves the emphasis from the lower to the upper peak. Raise RES to narrow both peaks.',
'Patch IN L and listen to both outputs. A separates the left and right phase filters. B changes the phase offset. Start at half MIX to hear the moving notches. At full MIX the magnitude curve is flat.',
'A tilts the spectrum around CUTOFF. Turn left for more bass and right for more treble. The midpoint is flat. B widens the transition and RES sharpens its edges.',
'A blends between two feedback taps tuned an octave apart. B detunes them in opposite directions. Start at center and increase RES for a ringing tail.',
'A moves three resonances through a vowel cycle. B adjusts their spacing. Try a slow sweep on a sustained saw wave with RES above halfway.',
'A raises the threshold for each frequency bin. RES makes the gate more selective away from CUTOFF. B sets the release from 10 ms to 1 s. The wet signal is delayed by 512 samples. Start fully wet. A quiet test impulse can leave the curve blank.',
'A rotates the feedback between two bands. B adds saturation to the feedback and RES sets its strength. Raise RES before sweeping A.',
'The input envelope tilts the spectrum around CUTOFF. A sets sensitivity and B sets release from 15 ms to 1 s. Listen for a bright attack followed by a darker tail.',
'A fades in up to nine resonances. B spreads them up to two octaves on either side of CUTOFF. Raise RES to hear the individual pitches.']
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
 const [,g,title,a,b,c,d]=rows.find(r=>+r[0]===mode)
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
 $('#description').innerHTML='<div class="cap">Type '+num(mode)+' / '+g+'</div><h2>'+title+'</h2><p>'+(mode>=71?extras[mode-59]:hints[groups.indexOf(g)]+' '+(extras[mode-59]||''))+'</p><div class="tip">A &nbsp; <b>'+(a||'–')+'</b><br>B &nbsp; <b>'+(b||'–')+'</b><br>C &nbsp; <b>'+(c||'–')+'</b><br>D &nbsp; <b>'+(d||'–')+'</b></div>'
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
