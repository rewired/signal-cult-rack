const rows=@@DATA@@, curves=@@CURVES@@, clips=@@CLIPS@@;

;SCManual.registerHelp("voice-focus",{
 icon:'@@ICON:filter_center_focus@@', summary:'Inspect one voice or hide traces without changing the audio.',
 example:voiceExample, title:"Voice focus & solo", keywords:"SUM dots Ctrl Shift Alt right-click visibility rings", applies:p=>p.id==="tour",
 html:()=>`<p>Click a display dot to focus a voice. Click it again for SUM. Double-click a display or ring dot to solo it visually. Double-click SUM to restore all voices. Audio remains unchanged.</p>
<p><b>Ctrl + right-click</b> a colored voice dot on the outer CV ring or in the display to toggle that voice. <b>Ctrl + Shift + right-click</b> toggles the same single voice. Shift has no additional effect here.</p><p><b>Ctrl + Alt + right-click</b> a dot to invert visibility for all connected voices. Previously hidden voices appear and visible voices disappear.</p><p>To restore one voice, find its slashed dot in the display. Ctrl + right-click it to show the voice again, or left-click it to show and focus it.</p>
<p><a href="#voices">See the display examples and SUM readouts</a></p>`
});

// Illustrative response curves, independent of the live audio engine.
function voiceExample(root) {
  const ui = SCManual.examples.stepByStep(root,{
    title:'Four voices · One display',
    hint:'Select a dot to focus a voice. Double-click it to solo the trace, or follow the steps below. SUM restores the full display in this example.',
    initial:{step:0,voice:3,hidden:0},
    steps:['SUM','Focus','Solo','Restore SUM'],
    transition(state,patch) {
      if ('hidden' in patch) return;
      if (state.step===2) state.hidden=15^(1<<state.voice);
      else if (state.step===1) state.hidden &= ~(1<<state.voice);
      else state.hidden=0;
    }
  });
  const colors=['#20e6c1','#ffb437','#6491ff','#f87099'];
  const dots=document.createElement('div');
  dots.className='sc-voice-dots';
  const display=document.createElement('div');
  ui.stage.append(display,dots);
  const buttons=colors.map((color,i)=>{
    const dot=document.createElement('button');
    dot.type='button';
    dot.style.setProperty('--voice',color);
    dot.textContent=String(i+1);
    dot.onclick=()=>ui.update({voice:i,step:ui.state.voice===i && ui.state.step===1 ? 0 : 1});
    dot.ondblclick=()=>ui.update({voice:i,step:2});
    dots.append(dot);
    return dot;
  });
  const toggle=document.createElement('button');
  toggle.type='button';
  toggle.onclick=()=>ui.update({hidden:ui.state.hidden^(1<<ui.state.voice),step:0});
  const invert=document.createElement('button');
  invert.type='button';
  invert.textContent='Invert visibility';
  invert.onclick=()=>ui.update({hidden:ui.state.hidden^15,step:0});
  const tools=document.createElement('div');
  tools.className='sc-ex-choices';
  tools.append(toggle,invert);
  ui.controls.insertBefore(tools,ui.controls.lastChild);

  ui.start(state=>{
    const {step,voice}=state;
    const mask=state.hidden;
    const visible=colors.filter((_,i)=>!(mask&(1<<i))).length;
    const caption=step===1?'Focus · Voice '+(voice+1):'SUM · '+visible+' of 4 visible';
    const paths=colors.map((color,i)=>{
      const hidden=Boolean(mask&(1<<i));
      const button=buttons[i];
      button.setAttribute('aria-pressed',String(i===voice));
      button.setAttribute('aria-label','Voice '+(i+1)+(hidden?' hidden':' visible'));
      button.classList.toggle('is-hidden',hidden);
      if(hidden) return '';
      const x=95+i*85;
      return `<path d="M12 82 H${x-50} C${x-12} 82 ${x-18} ${13+i*8} ${x} ${13+i*8} S${x+24} 120 ${x+98} 154"
        fill="none" stroke="${color}" stroke-width="4" opacity="${step===1&&i!==voice ? .22 : 1}"/>`;
    });
    display.innerHTML=`<svg viewBox="0 0 480 166" role="img" aria-label="Illustrative filter curves · ${caption}">
      <path d="M10 40H470 M10 82H470 M10 124H470 M95 8V158 M180 8V158 M265 8V158 M350 8V158" fill="none" stroke="#32363d"/>
      ${paths.join('')}</svg><strong>${caption}</strong>`;
    toggle.textContent=(mask&(1<<voice)?'Show':'Hide')+' voice '+(voice+1);
    return (step===1?'The other curves remain faint. ':step===2?'Slashes mark hidden voices. ':visible===0?'All traces are hidden. ':'SUM follows the visible voices. ')+'All four voices still reach the audio outputs.';
  });
}
