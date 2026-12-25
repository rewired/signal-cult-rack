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
}
