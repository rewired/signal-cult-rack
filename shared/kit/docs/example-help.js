SCManual.registerHelp('example-patches', {
 lesson:true, icon:'@@ICON:route@@', summary:'Find the transport, follow patch shortcuts and set up audio playback.',
  title: 'Using example patches',
  keywords: 'GOTO GLUE audio 2 shift navigation start stop reset RUN RST PatchMaster',
  example(root, state) {
    const ui = SCManual.examples.interactiveControl(root, {
      title:'Find the result',
      hint:'These maps show the main modules in rack order. The shortcuts belong to the named patch.',
      initial:{patch:state.assets['Pattern-dark'] ? 'pattern' : 'scenes'}
    });
    ui.choices('patch','Patch',[['pattern','Pattern'],['scenes','Four Scenes']]);
    ui.stage.classList.add('sc-patch-map');
    ui.start(({patch}) => {
      const scenes = patch === 'scenes';
      // Focus on the landmarks, grouping repeated voices and omitting utility modules.
      const rows = scenes ? [
        [['Shift+1','RUN / RST','PatchMaster','timing'],['Melody','Drift','Sequencer','timing'],['Osc 1–3','Voices','Delay L / R','audio']],
        [['Osc 4–9','Voices','Envelopes','audio'],['Mix L / R','Mixers','Reverb','audio'],['Out 1/2','Audio 2','Stereo device','audio']]
      ] : [
        [['Canvas','Format Master','Frame size','video'],['Shift+6','Pattern','Picture source','video'],['Shift+1','Result','Monitor','video']]
      ];
      ui.stage.innerHTML = rows.map(row => row.map(([tag,title,caption,kind]) =>
        '<div data-kind="'+kind+'"><strong>'+tag+'</strong><b>'+title+'</b><span>'+caption+'</span></div>'
      ).join('')).join('');
      return scenes
        ? 'Four Scenes starts stopped. Select a stereo device in Audio 2 at the lower right. Press Shift+1 to find PatchMaster at the upper left, then click RUN. RST returns to the start.'
        : 'Pattern displays immediately. Press Shift+1 to see Result and Shift+6 to change the pattern. This patch has no RUN button.';
    });
  },
  html: () => `<h3>Find a module</h3>
    <p>Open the patch in Rack. Move the pointer over the rack and press Shift with one of the numbers listed beside the download. GOTO moves the view to the named destination. GLUE labels describe each module’s job in this patch.</p>
    <p>Look for peach labels on voices and mixers, yellow on timing and modulation, and cyan on video. Use the chapter’s shortcut list to return to the result or transport.</p>
    <h3>When the patch has audio</h3>
    <p>Start with the volume low. Select a stereo device in Audio 2. Check that the first two outputs reach your speakers or headphones.</p>
    <h3>When the patch has a transport</h3>
    <p>Press Shift+1 to find the transport. Press RUN once to start and again to stop. Tap RST to return to the beginning. A visual example without a transport can display its result immediately.</p>`
});
