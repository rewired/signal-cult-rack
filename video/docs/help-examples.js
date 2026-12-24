// The diagrams use the same normalized ranges as the corresponding Rack controls.
const videoExamples = (() => {
  const clamp = n => Math.min(1, Math.max(0,n));
  const pct = n => Math.round(n * 100) + '%';

  function modulation(root) {
    const ui = SCManual.examples.interactiveControl(root, {
      title:'Pattern · Frequency',
      hint:'Move Input CV to drive both knobs. Set Depth to zero and compare the two readings, then change the base.',
      initial:{volts:3,base:8,depth:50,offset:0,bipolar:true,invert:false}
    });
    ui.stage.classList.add('sc-frequency');
    const dials = ['CV sets value','Add to knob'].map(title => {
      const dial = document.createElement('div');
      dial.innerHTML = '<b>'+title+'</b><div></div><strong></strong>';
      ui.stage.append(dial);
      return dial;
    });
    ui.range('volts','Input CV',-5,10,' V',.1);
    ui.range('base','Base',1,48,' cycles');
    ui.range('depth','Depth',0,100,'%');
    ui.range('offset','Offset',-100,100,'%');
    ui.choices('bipolar','Direct range',[[true,'±5 V'],[false,'0–10 V']]);
    ui.choices('invert','Direction',[[false,'Normal'],[true,'Inverted']]);
    ui.start(({volts,base,depth,offset,bipolar,invert}) => {
      // Pattern::processVideo and CvControl::update. Additive scale is 4.7 cycles/V.
      const saved = (base-1)/47, amount = depth/100*(invert ? -1 : 1);
      const direct = v => clamp(.5+(clamp((v+(bipolar?5:0))/10)-.5)*amount+offset/100);
      const add = v => clamp(saved+v*.1*amount+offset/100);
      [direct,add].forEach((fn,i) => {
        const span = [fn(-5)*100,fn(10)*100].sort((a,b)=>a-b);
        dials[i].querySelector('div').innerHTML = SCManual.cvDial(saved*100,fn(volts)*100,span);
        dials[i].querySelector('strong').textContent = (1+fn(volts)*47).toFixed(2)+' cycles';
      });
      return 'The pointer stays at '+base+' cycles. The arcs cover this slider’s −5 to +10 V sweep. '+
        (depth === 0 ? 'Before offset, direct mode holds 24.5 cycles and additive mode holds the base.' :
         'Only direct mode uses the selected voltage range. Add to knob uses the voltage itself.');
    });
  }

  function fields(root) {
    const width=320, height=192;
    const ui = SCManual.examples.imageComparison(root, {
      title:'Pixelate · MIX',
      hint:'The same source feeds every comparison. The field controls how much of a 32 px square mosaic appears at each point.',
      labels:['Input image','FLD A · Luminance','Result · MIX'],width,height,
      initial:{mode:'Add',bipolar:true,invert:false,depth:65,base:35}
    });
    const [source,field,result] = ui.canvases.map(c=>c.getContext('2d'));
    // Self-contained test pattern with fine detail and hard edges.
    source.fillStyle='#10132a';
    source.fillRect(0,0,width,height);
    for(let i=0;i<6;i++) {
      source.strokeStyle=['#fd5472','#fea853','#4ae0d2'][i%3];
      source.lineWidth=7;
      source.beginPath();
      source.arc(92,96,12+13*i,0,Math.PI*2);
      source.stroke();
    }
    source.lineWidth=10;
    for(let i=0;i<12;i++){
      source.strokeStyle=i%2?'#ff648a':'#5bebdb';
      source.beginPath();
      source.moveTo(176+i*18,192);
      source.lineTo(232+i*18,0);
      source.stroke();
    }
    const ramp=field.createLinearGradient(0,0,width,0);
    ramp.addColorStop(0,'black');
    ramp.addColorStop(1,'white');
    field.fillStyle=ramp;
    field.fillRect(0,0,width,height);
    const input=source.getImageData(0,0,width,height).data;
    const output=result.createImageData(width,height);
    const tile = new Uint8ClampedArray(input.length);
    // Square, Center sampling. The grid origin is the center of the image.
    for(let y=0;y<height;y++) for(let x=0;x<width;x++) {
      const center=4*((y-y%32+16)*width+x-x%32+16);
      const i=4*(y*width+x);
      for(let k=0;k<3;k++) tile[i+k]=(input[center+k]+input[center-4+k]+
        input[center-width*4+k]+input[center-width*4-4+k])/4;
      output.data[i+3]=255;
    }
    ui.choices('mode','Operation',['Add','Multiply','Replace'].map(v=>[v,v]));
    const polarity=ui.choices('bipolar','Polarity',[[true,'Bipolar'],[false,'Unipolar']]);
    ui.choices('invert','Field',[[false,'Normal'],[true,'Invert']]);
    ui.range('base','Base MIX',0,100,'%');
    ui.range('depth','Depth',0,100,'%');
    ui.start(({mode,bipolar,invert,base,depth})=>{
      const b=base/100,d=depth/100;
      for(const button of polarity.querySelectorAll('button')) button.disabled=mode==='Replace';
      // VideoSynthControls field routing with MIX in [0,1], default offset and limits.
      const mix = sample => {
        const u=invert?1-sample:sample;
        if(mode==='Replace') return b*(1-d)+u*d;
        if(mode==='Multiply') return clamp(b*(1-d)+b*d*u*(bipolar?2:1));
        return clamp(b+d*(bipolar?2*u-1:u));
      };
      for(let x=0;x<width;x++) {
        const a=mix((x+.5)/width);
        for(let i=x*4;i<input.length;i+=width*4)
          for(let k=0;k<3;k++) output.data[i+k]=input[i+k]+(tile[i+k]-input[i+k])*a;
      }
      result.putImageData(output,0,0);
      return 'MIX from left to right · '+[0,.5,1].map(x=>pct(mix(x))).join(' → ')+'. '+
        (mode==='Replace'?'Replace ignores polarity.':depth===0?'The base applies across the frame.':
         bipolar?'Middle gray preserves the base.':invert?'White is mapped to zero.':'Black is mapped to zero.');
    });
  }

  function attributes(root) {
    const ui=SCManual.examples.interactiveControl(root,{
      title:'Vector Transform · Shift Y',
      hint:'Follow the same eight shapes. The numbers are normalized source values. The dashed line marks their position before attribute mapping.',
      initial:{source:'Index',bipolar:false,amount:45,mode:'Add',cv:0}
    });
    const samples={
      Index:Array.from({length:8},(_,i)=>i/7),
      Random:[.41,.92,.16,.74,.31,.05,.52,.86],
      Selection:[0,0,.5,1,1,.5,0,0]
    };
    ui.choices('source','Source',Object.keys(samples).map(v=>[v,v]));
    ui.choices('mode','Mapping',[['Add','Add'],['Modulate CV','Modulate CV']]);
    ui.choices('bipolar','Polarity',[[false,'Unipolar'],[true,'Bipolar']]);
    ui.range('amount','Amount',-100,100,'%');
    ui.range('cv','CV offset',-40,40,'%');
    ui.start(({source,amount,bipolar,mode,cv})=>{
      const offset=cv/100;
      const y=u=>Math.round(22+220*clamp(u));
      const baseline=y(.5+offset);
      // sc::ResolvedAttribute::evaluate, illustrated with fixed example samples.
      const shapes=samples[source].map((u,i)=>{
        const weight=(bipolar?2*u-1:u)*amount/100;
        const end=y(.5+offset+weight*(mode==='Add'?(bipolar ? .5 : 1):offset));
        return `<g transform="translate(${32+64*i} 0)">
          <path d="M0 ${baseline}V${end}" stroke="#838594" stroke-width="2"/>
          <circle cy="${end}" r="14" fill="#24d9dc"/>
          <text y="278" text-anchor="middle" fill="#eee" font-size="20">${u.toFixed(2)}</text></g>`;
      });
      ui.stage.innerHTML=`<svg role="img" aria-label="Eight circles shifted vertically by ${source}. Values ${samples[source].map(v=>v.toFixed(2)).join(', ')}" viewBox="0 0 512 288">
        <path d="M0 ${baseline}H512" stroke="#aaa" stroke-dasharray="6 5" stroke-width="2"/>${shapes.join('')}</svg>`;
      return mode==='Modulate CV' && !cv ? 'Raise CV offset. Modulate CV needs a nonzero offset to move the shapes.' :
        (source==='Random'?'The example keeps the same random values. ':source==='Selection'?'The center pair has full selection weight. ':'Index follows the object order. ')+
        (bipolar?'A value of 0.50 is neutral.':'A value of 0.00 is neutral.');
    });
  }
  function locks(root) {
    const looks = db.CrtSim.lockExamples;
    const masks = {0:'Aperture Grille / RGB',6:'Dot Mask / Inline'};
    const ui = SCManual.examples.interactiveControl(root,{
      title:'CRT SIM · Hold the mask',
      hint:'Lock MASK TYPE and select the other factory look. Compare the preset with the applied controls. Unlocking leaves the current value in place until you load a look again.',
      initial:{look:0,mask:looks[0].mask,locked:false},
      transition(state,patch) {
        if ('look' in patch && !state.locked) state.mask=looks[state.look].mask;
      }
    });
    ui.stage.classList.add('sc-lock-demo');
    ui.choices('look','Factory look',looks.map((look,i)=>[i,look.name]));
    ui.choices('locked','Mask type',[[false,'Unlocked'],[true,'Locked']]);
    ui.start(({look,mask,locked})=>{
      const preset=looks[look];
      const picture=db.CrtSim.looks.find(([title])=>title===preset.name)[1];
      const mismatch=mask!==preset.mask;
      ui.stage.innerHTML=`<figure><img alt="Factory reference for ${preset.name}" src="${picture}">
        <figcaption>Factory reference · ${preset.name}</figcaption></figure>
        <div class="sc-mask-controls">
          <div class="sc-mask-current" data-locked="${locked}">
            ${SCManual.cvDial(mask*100/11,null,null)}
            <div><b>${locked?'@@ICON:lock@@ ':''}MASK TYPE</b><strong>${masks[mask]}</strong></div>
          </div>
          <div class="sc-mask-swatch" data-mask="${mask}" aria-hidden="true"></div>
          <div>Preset mask <b>${masks[preset.mask]}</b></div>
          <div>Pitch <b>${preset.pitch} px</b></div>
          <div>Lines <b>${preset.lines}</b></div>
        </div>`;
      return mismatch ? (locked?'The lock kept ':'The knob still holds ')+masks[mask]+'. '+(locked?'Pitch and lines followed the preset.':'Select the same preset again to apply its mask.') :
        (locked?'The current mask is locked. Choose '+looks[1-look].name+' to see what changes.':'The knob matches the factory mask. Lock it to keep this value across preset changes.');
    });
  }

  function camera(root,state) {
    const ui=SCManual.examples.interactiveControl(root,{
      title:'Compare two paths',
      hint:'Both clips show the same three-second cycle. Play them together or drag the position slider to inspect a still.',
      initial:{scene:state.active.id==='DistanceField3D'?'DistanceField3D':'Fractal',pair:0,phase:0}
    });
    ui.stage.classList.add('sc-path-pair');
    const players=[0,1].map(()=>{
      const figure=document.createElement('figure');
      const clip=document.createElement('video');
      clip.playsInline=true;
      clip.muted=true;
      clip.preload='auto';
      clip.loop=true;
      figure.append(clip,document.createElement('figcaption'));
      ui.stage.append(figure);
      return clip;
    });
    ui.choices('scene','Subject',[['Fractal','Fractal · Menger Sponge'],['DistanceField3D','Distance Field 3D · Link']]);
    ui.choices('pair','Compare',[[0,'Orbit / Turntable'],[1,'Fly through / Zoom']]);
    const play=document.createElement('button');
    play.type='button';
    ui.controls.append(play);
    const slider=ui.range('phase','Position',0,100,'%');
    let currentPair='', playing=false, token=0, frame;
    function stop() {
      token++;
      cancelAnimationFrame(frame);
      playing=false;
      players.forEach(clip=>clip.pause());
      play.textContent='Play both';
      play.setAttribute('aria-pressed','false');
    }
    // A static host may not implement byte ranges. Load the selected pair only,
    // giving both players seekable local media even on those hosts.
    let loading;
    function clearPair(){
      loading?.abort();
      for(const clip of players){
        if(clip.src.startsWith('blob:')) URL.revokeObjectURL(clip.src);
        clip.removeAttribute('src');
        clip.load();
      }
    }
    async function loadPair(paths){
      clearPair();
      loading=new AbortController();
      const {signal}=loading;
      play.disabled=slider.disabled=true;
      play.textContent='Loading clips…';
      paths.forEach((path,i)=>{
        const clip=players[i];
        clip.poster=path.poster;
        clip.setAttribute('aria-label',path.name);
        clip.nextElementSibling.textContent=path.name;
      });
      try {
        const media=await Promise.all(paths.map(async path=>{
          if(location.protocol==='file:' || path.src.startsWith('data:')) return path.src;
          const response=await fetch(path.src,{signal});
          if(!response.ok) throw new Error('Missing clip');
          return response.blob();
        }));
        if(signal.aborted || !root.isConnected) return;
        players.forEach((clip,i)=>{
          clip.src=typeof media[i]==='string'?media[i]:URL.createObjectURL(media[i]);
          clip.currentTime=Math.min(2.98,ui.state.phase*.03);
        });
        play.disabled=slider.disabled=false;
        play.textContent='Play both';
      } catch {
        if(signal.aborted) return;
        play.disabled=false;
        play.textContent='Retry loading clips';
        currentPair='';
      }
    }
    function tick(){
      if(!root.isConnected || !root.closest('dialog')?.open) return stop();
      const [master,other]=players;
      if(Math.abs(master.currentTime-other.currentTime)>.055 && !other.seeking) other.currentTime=master.currentTime;
      const percent=Math.round(master.currentTime/3*100);
      if(percent!==ui.state.phase) ui.update({phase:percent});
      frame=requestAnimationFrame(tick);
    }
    play.onclick=async()=>{
      if(!currentPair) return ui.update({});
      if(playing) {
        stop();
        ui.update({phase:ui.state.phase});
        return;
      }
      const version=++token;
      playing=true;
      play.textContent='Pause both';
      play.setAttribute('aria-pressed','true');
      try {
        await Promise.all(players.map(clip=>clip.play()));
        if(version===token) tick();
      } catch {
        if(version!==token) return;
        stop();
        play.textContent='Retry playback';
      }
    };
    root.querySelector('.sc-ex-head button').addEventListener('click',stop,true);
    slider.addEventListener('input',stop,true);
    root.closest('dialog').addEventListener('close',()=>{stop();clearPair();},{once:true});
    ui.start(({scene,pair,phase})=>{
      const key=scene+pair;
      if(key!==currentPair) {
        stop();
        currentPair=key;
        const paths=db[scene].paths;
        loadPair((pair?[1,2]:[0,3]).map(index=>paths[index]));
      }
      if(!playing && !slider.disabled) for(const clip of players) clip.currentTime=Math.min(2.98,phase*.03);
      return pair?'Compare the near and far edges. Fly through changes their relative positions. Zoom changes magnification from 1× to 8× and back.':
        'Follow one face. Orbit moves the viewpoint. Turntable moves the surface under a fixed light.';
    });
  }
  function sockets(root,state) {
    const m = db.DistanceField;
    const id = 'P0', knob = m.ref[id], jack = m.ref[m.cv[id]];
    const ui = SCManual.examples.interactiveControl(root,{
      title:'Distance Field · One reference row',
      hint:'Try both parts of the row. The chapter uses the same symbols to locate the control and its CV input on the full panel.',
      initial:{target:'knob'}
    });
    ui.choices('target','Locate',[['knob',knob[2]+' ⌖'],['jack','CV IN ⌖']]);
    // Use panel units, just like the chapter locator. The image follows the manual theme.
    const y = knob[1]-15;
    ui.stage.innerHTML = '<svg viewBox="0 '+y+' 154 30" role="img">'+
      '<image width="'+m.size[0]+'" height="380" href="'+state.assets['DistanceField-'+state.theme]+'"/>'+
      '<circle r="13" fill="none" stroke="#ffb437" stroke-width="2"/></svg>';
    const ring = ui.stage.querySelector('circle');
    ui.start(({target}) => {
      const [x,y,name] = target==='knob' ? knob : jack;
      ring.setAttribute('cx',x);
      ring.setAttribute('cy',y);
      ring.ownerSVGElement.setAttribute('aria-label','Distance Field with '+name+' marked');
      return target==='knob' ? 'The name points to the A SIZE XY knob. Turn it to set the size of shape A.' :
        'CV IN points to the matching input on the left. Patch a modulation signal here.';
    });
  }

  function cables(root) {
    const ui = SCManual.examples.interactiveControl(root,{
      title:'Same picture, different destination',
      hint:'Keep Pattern OUT connected at one end. Move the other end between two inputs on Blend.',
      initial:{destination:'image'}
    });
    ui.choices('destination','Blend input',[['image','A'],['mask','MASK']]);
    ui.start(({destination}) => {
      const mask = destination==='mask';
      ui.stage.innerHTML = '<strong>Pattern OUT → Blend '+(mask?'MASK':'A')+'</strong>'+
        cableDrawing(mask?1:3,'destination');
      return mask ? 'MASK uses brightness to control the blend. Both plugs now have two narrow rings and the cable has a light stripe.' :
        'A receives the full picture. Both plugs have two wide rings and the cable has a dark stripe.';
    });
  }

  function sharing(root) {
    const ui = SCManual.examples.interactiveControl(root,{
      title:'Follow the sender name',
      hint:'Choose your platform. In Video Receive, look for the name shown under Sending in Video Send.',
      initial:{platform:'win'}
    });
    const systems = {
      win:['Windows','Spout','Open the Spout sender list in the receiving app and select the name from Video Send.'],
      mac:['macOS','Syphon','Select the named Syphon server. If the stop sign appears, check the build instructions below.'],
      linux:['Linux','PipeWire','Check that PipeWire and a session manager are running. Choose a video source offering packed BGRA.']
    };
    ui.choices('platform','Platform',Object.entries(systems).map(([id,[label]])=>[id,label]));
    ui.stage.classList.add('sc-sharing-path');
    ui.start(({platform}) => {
      const [,protocol,tip] = systems[platform];
      ui.stage.innerHTML = '<span>Pattern</span><strong>Video Send</strong><b>'+protocol+
        '</b><strong>Video Receive</strong><span>Monitor</span>';
      return tip;
    });
  }
  return {modulation,fields,attributes,locks,camera,sockets,cables,sharing};
})();
