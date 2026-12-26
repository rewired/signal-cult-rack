{
const patches=@@KEYNOTEPATCHES@@,audio=@@KEYNOTEAUDIO@@,crossing=@@CROSSINGPATCH@@,tide=@@TIDEPATCH@@;
const dark=['C♯ minor','A major'],light=['A minor','F major 7'];
// Name, description, clip times of the two played chords.
const rigs=[
 ['Voltage','172 BPM · Neurofunk. The bass slides, repeats and changes every two bars.',dark,[11.5,22.7]],
 ['Body','126 BPM · EBM sequence. The bass machine moves with the lowest note.',light,[10,22.7]],
 ['Horizon','96 BPM · Film ostinato. Six notes run over four accents.',light,[12,25.3]],
 ['Smoke','82 BPM · Trip-hop. Chords sit behind a crooked break.',light,[11.5,19.3]]
];
SCManual.registerPageHook('score-language',({$})=>{
 $('#threeInputs').onclick=()=>SCManual.download('Three Inputs.score',@@THREEINPUTS@@,'text/plain;charset=utf-8');
});
SCManual.registerPageHook('score-play',({$})=>{
 const host=$('#keynoteRigs');
 host.innerHTML=rigs.map(([name,text,chords],i)=>`<section><h3>${name}</h3><p>${text}</p>
 <audio controls preload="none" aria-label="${name}"></audio>
 <div class="rigActions">${chords.map((c,k)=>`<button data-rig="${i}" data-chord="${k}">@@ICON:play_arrow@@ ${c}</button>`).join('')}
 <button data-patch="${i}">@@ICON:download@@ ${name}.vcv</button></div></section>`).join('');
 const players=[...host.querySelectorAll('audio')];
 players.forEach((player,i)=>{
  player.src=audio[i];
  player.onplay=()=>players.forEach(other=>{if(other!==player)other.pause()});
 });
 host.onclick=e=>{
  const button=e.target.closest('button');
  if(!button)return;
  if(button.dataset.patch)return SCManual.download('Keynote - '+rigs[button.dataset.patch][0]+'.vcv',patches[button.dataset.patch]);
  const player=players[button.dataset.rig];
  // One second earlier, so the change itself is audible.
  player.currentTime=rigs[button.dataset.rig][3][button.dataset.chord]-1;
  player.play().catch(()=>{});
 };
 return ()=>players.forEach(player=>{player.pause();player.removeAttribute('src')});
});
SCManual.registerPageHook('score-send',({$})=>{
 $('#crossingPatch').onclick=()=>SCManual.download('Crossing.vcv',crossing);
 $('#tidePatch').onclick=()=>SCManual.download('Tide.vcv',tide);
});
const workshopPatch=@@THREELINES@@;
function workshopTools({$,state}){
 const host=$('article') || document;
 host.querySelectorAll('[data-shot]').forEach(img=>{
  img.src=state.assets[img.dataset.shot];
  img.parentElement.onclick=()=>{
   const dialog=document.createElement('dialog');
   dialog.className='scFull';
   const close=document.createElement('button');
   close.textContent='Close';
   close.onclick=()=>dialog.close();
   const picture=img.cloneNode();
   picture.onclick=()=>picture.classList.toggle('scZoom');
   dialog.append(close,picture);
   host.appendChild(dialog);
   dialog.onclose=()=>dialog.remove();
   dialog.showModal();
  };
 });
 host.querySelectorAll('.saveLesson').forEach(button=>{
  const source=button.parentElement.previousElementSibling.textContent;
  const name=source.match(/\(score "([^"]+)"/)[1]+'.score';
  button.textContent='Download '+name;
  button.onclick=()=>SCManual.download(name,source+'\n','text/plain;charset=utf-8');
 });
}
for(const id of ['score-first','score-harmony','score-arrange','score-arp','score-diagnostics','score-repair'])SCManual.registerPageHook(id,workshopTools);
SCManual.registerPageHook('score-three-lines',ctx=>{
 workshopTools(ctx);
 const {$}=ctx;
 $('#linesPatch').onclick=()=>SCManual.download('Three Lines.vcv',workshopPatch);
 for(const [selector,name,id] of [['#linesNotes','Glass Steps',101],['#linesRouter','Three Lines',102]]){
  $(selector).onclick=()=>SCManual.download(name+'.score',workshopPatch.modules.find(m=>m.id===id).data.program+'\n','text/plain;charset=utf-8');
 }
 const choices=[...$('#routeChoice').querySelectorAll('button')];
 function select(i){
  choices.forEach((b,j)=>b.setAttribute('aria-pressed',String(j===i)));
  $('#glassName').textContent=['Bass','Pulse','Air'][i]+' +12';
  $('#glassHear').textContent=['Listen for a low, steady shape an octave above A.','Listen for short offbeats an octave above B.','Listen for the upper melody an octave above C.'][i];
 }
 choices.forEach((b,i)=>b.onclick=()=>select(i));
 select(0);
});
SCManual.registerPageHook('score-macros',ctx=>{
 workshopTools(ctx);
 const {$}=ctx;
 const sliders=[...$('#macroLab').querySelectorAll('input')];
 function update(){
  const [base,depth,volts]=sliders.map(el=>Number(el.value));
  const raw=base/100+depth/100*volts/10;
  const v=Math.max(0,Math.min(1,raw));
  $('#baseRead').textContent=base+'%';
  $('#depthRead').textContent=depth+'%';
  $('#voltRead').textContent=volts.toFixed(1)+' V';
  $('#directV').textContent=(10*v).toFixed(2)+' V';
  $('#inverseV').textContent=(10*(1-v)).toFixed(2)+' V';
  $('#mathRead').textContent='M1 = '+(base/100).toFixed(2)+' + ('+(depth/100).toFixed(2)+' × '+(volts/10).toFixed(2)+') = '+raw.toFixed(3)+(v!==raw?' → limited to '+v:'');
 }
 sliders.forEach(el=>el.oninput=update);
 $('#macroReset').onclick=()=>{sliders.forEach(el=>el.value=el.defaultValue);update()};
 update();
});
SCManual.registerPageHook('score-nodes',({$})=>{
 const q=$('#nodeQuery'), rows=[...$('.scLookup').querySelectorAll('tbody tr')];
 q.oninput=()=>{
  const text=q.value.toLowerCase().trim();
  let n=0;
  for(const row of rows){
   const match=row.textContent.toLowerCase().includes(text);
   row.hidden=!match;
   if(match)n++;
  }
  $('#nodeCount').textContent=n+' of '+rows.length+' entries';
 };
 q.oninput();
});
}

SCManual.registerPageHook('score-meter',({$})=>{
 const meterPatches=@@METERPATCHES@@;
 $('#fiveSeven').onclick=()=>SCManual.download('Five and Seven.vcv',meterPatches[0]);
 $('#threeFive').onclick=()=>SCManual.download('Three against Five.vcv',meterPatches[1]);
});

SCManual.registerPageHook('score-rhythm',({$})=>{
 const downloads=@@RHYTHMPATCHES@@;
 downloads.forEach(([name,data],i)=>{
  $('#rhythmPatch'+i).onclick=()=>SCManual.download(name+'.vcv',data);
 });
});
