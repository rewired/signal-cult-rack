/* Patchport interactive manual hooks (drum inspector & CV Influence calculator). */
(function () {
  function renderHits($) {
    const btns = [...document.querySelectorAll('#hits button')];
    const sig = $('#signals');
    if (!sig) return;
    sig.innerHTML = btns
      .map((b, i) => {
        const on = b.getAttribute('aria-pressed') === 'true';
        return (
          '<div style="color:' + (on ? 'var(--a-text)' : 'var(--sc-muted)') + '">' +
          (i + 1) + ' · ' + (on ? '10' : '0') + ' V gate · ' + ['−2', '−1.833', '−1.5'][i] +
          ' V · MIDI ' + [36, 38, 42][i] + '</div>'
        );
      })
      .join('');
  }

  function calculate($) {
    const r = +$('#range').value;
    const v = +$('#volt').value;
    const b = +$('#base').value;
    const d = +$('#depth').value;
    const direct = $('#mode').selectedIndex === 1;
    const low = Math.min(0, r);
    const high = Math.abs(r);
    const x = Math.min(high, Math.max(low, v));
    const y = direct ? (100 * (x - low)) / (high - low) : b + (d * x) / high;
    $('#volts').value = v + ' V';
    $('#baseVal').value = b + '%';
    $('#depthVal').value = d + '%';
    $('#base').disabled = $('#depth').disabled = direct;
    $('#bar').value = Math.min(100, Math.max(0, y));
    $('#answer').value = +$('#bar').value.toFixed(2) + '%';
  }

  window.SCManual.registerPageHook('drums', ({ $ }) => {
    const hits = $('#hits');
    if (hits) {
      hits.onclick = e => {
        const btn = e.target.closest('button');
        if (!btn) return;
        btn.setAttribute('aria-pressed', String(btn.getAttribute('aria-pressed') !== 'true'));
        renderHits($);
      };
    }
    renderHits($);
  });

  window.SCManual.registerPageHook('mapping', ({ $ }) => {
    const calc = $('#calc');
    if (calc) {
      calc.oninput = () => calculate($);
      calculate($);
    }
  });
})();

;SCManual.registerHelp("assign",{
 icon:'@@ICON:assignment_turned_in@@', summary:'Connect a CV row to a parameter in the plug-in editor.',
 example:assignExample, title:"Learn & Assign", keywords:"VST3 CV row target parameter search editor", applies:p=>["host","cv"].includes(p.id),
 html:()=>`<p>Load a synth, hold a note and click a CV row. Select <strong>Learn</strong> and move the cutoff in the VST3 editor. If no edit is reported, search <strong>All parameters</strong>. Press Enter when only one result remains.</p><p>Choose the voltage range that matches your source before connecting the cable. In Direct CV mode the endpoints correspond to 0% and 100%.</p><a href="#mapping">Try the cutoff mapping and open Base and Influence</a>`
});

// The panel is the manual capture. The example picker stays local to this dialog.
function assignExample(root,state) {
  const ui=SCManual.examples.stepByStep(root,{
    title:'Map a synth parameter',
    hint:'Choose a CV row on the panel, arm Learn and move the example cutoff. The picker simulates a loaded synth. No VST3 is required.',
    steps:['Choose row','Learn','Edit or search','Assigned'],
    initial:{step:0,row:1,target:'Cutoff',search:false},
    transition(s,patch) {
      if ('step' in patch && s.step<3) {
        s.search=false;
        s.target='Cutoff';
      }
    }
  });
  const image=state.assets['PluginHost-'+state.theme] || state.assets['PluginHost-dark'];
  ui.stage.classList.add('sc-assign');
  ui.stage.innerHTML=`<div class="sc-assign-crop"><div class="sc-assign-panel"><img alt="Patchport host with six CV inputs"></div></div>
    <div class="sc-picker">
      <strong></strong>
      <p></p>
      <button type="button" class="sc-arm">Learn</button>
      <div class="sc-editor">
        <label>Cutoff <input type="range" min="0" max="100" value="45"></label>
        <button type="button">All parameters</button>
      </div>
      <div class="sc-find">
        <label>All parameters <input type="search" placeholder="Search for cutoff"></label>
        <div></div>
      </div>
      <div class="sc-mapped"></div>
    </div>`;
  const panel=ui.stage.querySelector(".sc-assign-panel"), picker=ui.stage.lastElementChild;
  panel.firstElementChild.src=image;
  const rows=Array.from({length:6},(_,i)=>{
    const button=document.createElement('button');
    button.type='button';
    button.style.top=(17.2+10*i)+'%';
    button.onclick=()=>ui.update({row:i+1,step:1});
    panel.append(button);
    return button;
  });
  const arm=picker.querySelector('.sc-arm');
  const editor=picker.querySelector('.sc-editor');
  const find=picker.querySelector('.sc-find');
  const mapped=picker.querySelector('.sc-mapped');
  const input=find.querySelector('input');
  const matches=find.querySelector('div');
  const assign=target=>ui.update({step:3,target});
  arm.onclick=()=>{ ui.update({step:2}); editor.querySelector('input').focus(); };
  editor.querySelector('input').oninput=()=>assign('Cutoff');
  editor.querySelector('button').onclick=()=>{ui.update({search:true});input.focus();};
  function filter() {
    const names=['Cutoff','Resonance','Envelope depth'].filter(name=>name.toLowerCase().includes(input.value.trim().toLowerCase()));
    matches.replaceChildren();
    for(const name of names){
      const choice=document.createElement('button');
      choice.type='button';
      choice.textContent=name;
      choice.onclick=()=>assign(name);
      matches.append(choice);
    }
    if(!names.length) matches.textContent='No match. Try “cut”.';
  }
  input.oninput=filter;
  input.onkeydown=e=>{
    if(e.key==='Enter' && matches.childElementCount===1){
      e.preventDefault();
      matches.firstElementChild.click();
    }
  };
  ui.start(({step,row,search,target})=>{
    rows.forEach((button,i)=>{
      const active=i+1===row;
      button.setAttribute('aria-pressed',String(active));
      button.setAttribute('aria-label','CV '+(i+1)+(active&&step===3?' · '+target:''));
      button.textContent=active&&step===3?target:'CV '+(i+1);
    });
    picker.querySelector('strong').textContent='CV '+row+' · '+['Input','Parameter picker','Parameter picker','Mapping'][step];
    picker.querySelector('p').textContent=[
      'Select a caption between its jack and knob.',
      'Listen for the next parameter change in the editor.',
      search?'Find a parameter and press Enter when one result remains.':'Move a control in the VST3 editor.',
      'Assigned to CV '+row
    ][step];
    arm.hidden=step!==1;
    editor.hidden=step!==2 || search;
    find.hidden=step!==2 || !search;
    mapped.hidden=step!==3;
    mapped.textContent='CV '+row+' → '+target;
    if(!editor.hidden) editor.querySelector('input').value=45;
    if(!find.hidden){ input.value='';filter(); }
    if(step===3) rows[row-1].focus({preventScroll:true});
    return ['The highlighted row will receive the assignment.',
      'In Rack, open the VST3 editor before using Learn.',
      search?'This list contains three example parameters.':'If the editor reports no change, choose All parameters.',
      'Check the row caption, then choose a voltage range that matches your source.'][step];
  });
}
