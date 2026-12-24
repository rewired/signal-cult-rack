// Browser studies isolate one signal path at a time. Patch settings come from the downloads.
const tutorialExamples = (() => {
  const patches = @@LESSONCONTROLS@@;
  const tau = 2 * Math.PI;
  const clamp = x => Math.max(0, Math.min(1, x));
  const mix = (a,b,t) => a + (b-a)*t;
  const blend = (a,b,t) => a.map((v,i) => mix(v,b[i],t));
  const rgb = color => 'rgb(' + color.map(x => Math.round(255*clamp(x))).join(',') + ')';

  function ramp(stops,t) {
    const i = Math.max(1, stops.findIndex(s => s[0] >= clamp(t)));
    const a = stops[i-1], b = stops[i];
    return blend(a.slice(1,4), b.slice(1,4), clamp((t-a[0])/(b[0]-a[0])));
  }

  function canvas(parent,width,height,label) {
    const el = document.createElement('canvas');
    el.width = width;
    el.height = height;
    el.setAttribute('role','img');
    el.setAttribute('aria-label',label);
    parent?.append(el);
    return el.getContext('2d');
  }

  function quantize(v,steps,patch) {
    const q = patch.VideoQuantizer;
    const k = Math.min(steps-1, Math.floor(steps*clamp((v-.5)*q[1]+.5+q[2])));
    return {k, angle:k/steps*patch.TileSampler[7], high:(k+1)/steps,
      color:rgb(ramp(patch.palette,k/(steps-1)))};
  }

  function wedge(ctx,x,y,size,bin) {
    ctx.save();
    ctx.translate(x,y);
    ctx.rotate(bin.angle*tau/360);
    ctx.scale(size,size);
    ctx.fillStyle = bin.color;
    ctx.beginPath();
    ctx.moveTo(-.5,-.4);
    ctx.lineTo(.5,0);
    ctx.lineTo(-.5,.4);
    ctx.fill();
    ctx.restore();
  }

  function quarter(root) {
    const patch = patches.quarter, tile = patch.TileSampler;
    const ui = SCManual.examples.interactiveControl(root,{
      title:'One turn, two step counts',
      hint:'Watch the outlined wedge in this fixed noise sample. The dial marks every available direction. Set SCALE to zero to isolate rotation.',
      initial:{steps:patch.VideoQuantizer[0], scale:100*tile[6], column:8}
    });
    const ctx = canvas(ui.stage,960,396,'Wedge grid and angle dial for the selected middle-row tile');
    ui.choices('steps','STEPS',[[4,'4'],[8,'8']]);
    ui.range('column','Column',1,tile[0]);
    ui.range('scale','SCALE',0,100,'%');
    ui.start(({steps,scale,column}) => {
      ctx.clearRect(0,0,960,396);
      let focus;
      for (let y=0;y<tile[1];y++) for (let x=0;x<tile[0];x++) {
        const input = .5 + .21*Math.sin(.82*x+.45*y) + .17*Math.cos(1.3*y-.32*x);
        const bin = quantize(input,steps,patch);
        wedge(ctx,22+44*x,22+44*y,40*mix(1,bin.high,scale/100),bin);
        if (x===column-1 && y===4) {
          focus = bin;
          ctx.strokeStyle = '#fff';
          ctx.lineWidth = 3;
          ctx.strokeRect(44*x,44*y,44,44);
        }
      }
      ctx.strokeStyle = '#717682';
      ctx.beginPath();
      ctx.arc(840,171,94,0,tau);
      ctx.stroke();
      for (let i=0;i<steps;i++) {
        ctx.fillStyle = i===focus.k ? focus.color : '#eef1ff';
        ctx.beginPath();
        ctx.arc(840+94*Math.cos(tau*i/steps),171+94*Math.sin(tau*i/steps),i===focus.k?16:9,0,tau);
        ctx.fill();
      }
      wedge(ctx,840,171,110,focus);
      ctx.fillStyle = 'white';
      ctx.font = 'bold 42px sans-serif';
      ctx.textAlign = 'center';
      ctx.fillText(focus.angle+'°',840,348);
      return 'TURN '+tile[7]+'° ÷ '+steps+' = '+tile[7]/steps+'° per step. LOW sets rotation to '+focus.angle+'°. HIGH sets size to '+Math.round(100*mix(1,focus.high,scale/100))+'% at this SCALE.';
    });
  }

  function tidal(root) {
    const t = patches.tidal.TimeField;
    const ui = SCManual.examples.interactiveControl(root,{
      title:'Read the frame history',
      hint:'Each island has a fixed example RAND value. The strip runs from newest on the left to oldest on the right. Try DEPTH at zero, then raise it.',
      initial:{island:2,depth:t[2]*100}
    });
    const ctx = canvas(ui.stage,900,352,'Five islands above a 20-frame history with the sampled frames outlined');
    const history = Array.from({length:t[0]},(_,i) =>
      [.5+.45*Math.cos(.26*i+1.6),.48+.38*Math.cos(.35*i),.55+.42*Math.cos(.26*i-.25)]);
    const islands = [[94,115,74],[266,151,88],[456,105,83],[634,152,79],[807,104,72]];
    ui.choices('island','Island',islands.map((_,i)=>[i,'ABCDE'[i]]));
    ui.range('depth','DEPTH',0,100,'%');
    ui.start(({island,depth}) => {
      ctx.clearRect(0,0,900,352);
      let age;
      islands.forEach(([x,y,r],i) => {
        const delay = (t[0]-1)*clamp(t[1]+depth/100*(i/4)**(2**t[4]));
        if (i===island) age = delay;
        const sample = blend(history[Math.floor(delay)],history[Math.ceil(delay)],delay%1);
        ctx.fillStyle = rgb(blend(history[0],sample,t[10]));
        ctx.beginPath();
        for (let j=0;j<100;j++) {
          const a = j*tau/100, d = r*(1+.11*Math.cos(3*a+i)+.07*Math.sin(5*a));
          ctx.lineTo(x+d*Math.cos(a),y+d*Math.sin(a));
        }
        ctx.closePath();
        ctx.fill();
        ctx.lineWidth = 7;
        ctx.strokeStyle = 'white';
        if (i===island) ctx.stroke();
        ctx.font = 'bold 44px sans-serif';
        ctx.textAlign = 'center';
        ctx.strokeStyle = '#10121e';
        ctx.strokeText('ABCDE'[i],x,y+15);
        ctx.fillStyle = 'white';
        ctx.fillText('ABCDE'[i],x,y+15);
      });
      const w = 880/t[0];
      history.forEach((c,i) => {
        ctx.fillStyle = rgb(c);
        ctx.fillRect(12+i*w,284,w-4,56);
      });
      const lo = Math.floor(age), hi = Math.ceil(age);
      ctx.strokeStyle = 'white';
      ctx.lineWidth = 5;
      ctx.strokeRect(10+w*lo,280,w*(hi-lo+1),64);
      ctx.fillStyle = 'white';
      ctx.fillRect(7+w*(age+.5),255,6,24);
      return 'Island '+'ABCDE'[island]+' · RAND '+(island/4).toFixed(2)+' · '+Number(age.toFixed(2))+' frames back. '+
        (lo===hi?'Read frame '+lo:'Interpolate between frames '+lo+' and '+hi)+
        ' (0 = now). MIX blends '+Math.round(t[10]*100)+'% of that sample with the current colour.';
    });
  }

  // A small periodic Gray–Scott study. Cache only the fixed snapshot, never a dialog.
  const snapshots = new Map();
  function growth(patch) {
    if (snapshots.has(patch)) return snapshots.get(patch);
    const p = patch.ReactionDiffusion;
    const h = p[5], w = Math.round(h*16/9), n = w*h;
    let a = new Float32Array(n).fill(1), b = new Float32Array(n);
    let nextA = new Float32Array(n), nextB = new Float32Array(n);
    let seed = p[7];
    const random = () => ((seed = (1664525*seed+1013904223)>>>0)/4294967296);
    for (let j=0;j<n*p[6]/48;j++) {
      const centre = Math.floor(random()*n);
      for (let y=-3;y<=3;y++) for (let x=-3;x<=3;x++) {
        if (x*x+y*y>10) continue;
        const i = (centre+y*w+x+n)%n;
        a[i] = .45;
        b[i] = .55;
      }
    }
    const lap = (v,i,l,r,u,d) => .2*(v[l]+v[r]+v[i+u]+v[i+d]) +
      .05*(v[l+u]+v[l+d]+v[r+u]+v[r+d])-v[i];
    for (let iteration=0;iteration<170;iteration++) {
      for (let y=0;y<h;y++) {
        const u = y ? -w : n-w, d = y===h-1 ? w-n : w;
        for (let x=0;x<w;x++) {
          const i = y*w+x, l = x ? i-1 : i+w-1, r = x===w-1 ? i-w+1 : i+1;
          const reaction = a[i]*b[i]*b[i];
          nextA[i] = clamp(a[i]+p[2]*lap(a,i,l,r,u,d)+p[0]*(1-a[i])-reaction);
          nextB[i] = clamp(b[i]+p[3]*lap(b,i,l,r,u,d)+reaction-(p[0]+p[1])*b[i]);
        }
      }
      [a,nextA] = [nextA,a];
      [b,nextB] = [nextB,b];
    }
    const at = (x,y) => b[((y+h)%h)*w+(x+w)%w];
    function sample(x,y) {
      const i = Math.floor(x), j = Math.floor(y);
      return clamp(p[10]*mix(mix(at(i,j),at(i+1,j),x-i),mix(at(i,j+1),at(i+1,j+1),x-i),y-j));
    }
    const result = {w,h,sample};
    snapshots.set(patch,result);
    return result;
  }

  function paint(ctx, pixel) {
    const {width,height} = ctx.canvas;
    const frame = ctx.createImageData(width,height);
    let i = 0;
    for (let y=0;y<height;y++) for (let x=0;x<width;x++) {
      const color = pixel(x,y);
      for (const v of color) frame.data[i++] = 255*v;
      frame.data[i++] = 255;
    }
    ctx.putImageData(frame,0,0);
  }

  function molten(root) {
    const patch = patches.molten, r = patch.Relief;
    const ui = SCManual.examples.interactiveControl(root,{
      title:'Recesses and ridges',
      hint:'Drag the divider across the copper surface. Both halves use the same frozen growth and light. Compare opposite effective HEIGHT values, then try zero.',
      initial:{height:4*r[0],azimuth:r[4]}
    });
    const {w,h,sample} = growth(patch);
    const ctx = canvas(null,2*w,2*h,'Copper relief');
    const colors = Array.from({length:256},(_,i)=>ramp(patch.palette,i/255));
    const elevation = r[5]*tau/360, z = Math.sin(elevation);
    const gloss = 2**(9-7*r[1]);
    function shade(height,azimuth) {
      const lx = Math.cos(azimuth*tau/360)*Math.cos(elevation);
      const ly = Math.sin(azimuth*tau/360)*Math.cos(elevation);
      const halfLength = Math.sqrt(2+2*z);
      const scale = height*h/720;
      paint(ctx,(col,row) => {
        const x = col/2, y = row/2;
        const nx = scale*(sample(x-.5,y)-sample(x+.5,y));
        const ny = scale*(sample(x,y+.5)-sample(x,y-.5));
        const length = Math.sqrt(1+nx*nx+ny*ny);
        const dot = (nx*lx+ny*ly+z)/length;
        const diffuse = r[7]+r[6]*clamp((Math.max(0,dot)-.5)*r[3]+.5);
        const spec = r[6]*r[2]*Math.max(0,dot)*Math.max(0,(dot+1/length)/halfLength)**gloss;
        return colors[Math.round(255*sample(x,y))].map(c=>c*diffuse+spec);
      });
      return ctx.canvas.toDataURL();
    }
    ui.choices('height','|HEIGHT|',[0,r[0],4*r[0]].map(v=>[v,v+' px']));
    ui.choices('azimuth','Light', [r[4],r[4]+180].map(v=>[v,v+'°']));
    ui.start(({height,azimuth}) => {
      ui.stage.innerHTML = SCManual.comparison({
        original:shade(-height,azimuth),originalAlt:'Recessed copper pattern',
        src:shade(height,azimuth),alt:'Raised copper pattern',label:'Reveal negative HEIGHT on the left'
      });
      return height ? 'Left −'+height+' px · Right +'+height+' px. Follow a highlight across the divider. Negative Influence lowers HEIGHT on a positive kick. It takes enough modulation to cross zero.' :
        'Both sides are flat. The colour ramp still shows the growth pattern.';
    });
  }


  function cellular(root) {
    const patch = patches.cellular, tile = patch.TileSampler, trace = patch.Contour;
    const ui = SCManual.examples.stepByStep(root,{
      title:'From flow to tiles',
      hint:'Follow one simulated snapshot through the patch. Compare four and eight directions in Shoal.',
      steps:['Undertow','Bloom','Trace','Shoal'],
      initial:{step:0,steps:patch.VideoQuantizer[0]}
    });
    const ctx = canvas(ui.stage,960,540,'Flow field study');
    const {w,h,sample} = growth(patch);
    const vortex = (x,y) => Math.atan2(y,x)+tau*(.25+patch.Vortex[5]*Math.hypot(x,y));
    // One backward displacement illustrates advection without running the live feedback loop.
    function bloom(x,y) {
      const angle = vortex(x/w-.5,y/h-.5);
      const distance = patch.ReactionDiffusion[9]*h;
      return sample(x-distance*Math.cos(angle),y-distance*Math.sin(angle));
    }
    const texture = canvas(null,480,270,'Growth');
    paint(texture,(x,y) => {
      const v = bloom(x*w/480,y*h/270);
      return [v,v,v];
    });
    function arrow(x,y,angle,size) {
      ctx.save();
      ctx.translate(x,y);
      ctx.rotate(angle);
      ctx.beginPath();
      ctx.moveTo(-size,0);
      ctx.lineTo(size,0);
      ctx.lineTo(.45*size,-.45*size);
      ctx.moveTo(size,0);
      ctx.lineTo(.45*size,.45*size);
      ctx.stroke();
      ctx.restore();
    }
    const stepsControl = ui.choices('steps','STEPS',[[4,'4'],[8,'8']]);
    ui.start(({step,steps}) => {
      stepsControl.style.display = step===3 ? '' : 'none';
      ctx.clearRect(0,0,960,540);
      ctx.strokeStyle = '#71efe0';
      ctx.lineWidth = 3;
      if (step===0) {
        for (let y=30;y<540;y+=60) for (let x=30;x<960;x+=60)
          arrow(x,y,vortex(x/960-.5,y/540-.5),21);
      } else if (step<3) {
        ctx.globalAlpha = step===1 ? 1 : .45;
        ctx.drawImage(texture.canvas,0,0,960,540);
        ctx.globalAlpha = 1;
      }
      if (step>=2) {
        const stride = step===2 ? 2 : 1, radius = trace[9]*h/720;
        for (let j=0;j<tile[1];j+=stride) for (let i=0;i<tile[0];i+=stride) {
          const x = (i+.5)/tile[0]*w, y = (j+.5)/tile[1]*h;
          const dx = bloom(x+radius,y)-bloom(x-radius,y);
          const dy = bloom(x,y+radius)-bloom(x,y-radius);
          const mag = Math.hypot(dx,dy);
          const strength = mag<=trace[11] ? 0 : clamp(trace[1]*mix(mag,1,trace[10]));
          const angle = Math.atan2(dx,-dy);
          const cx = x/w*960, cy = y/h*540;
          if (step===2) {
            if (strength) arrow(cx,cy,angle,7+9*strength);
          } else {
            const bin = quantize((angle/tau+1)%1,steps,patch);
            wedge(ctx,cx,cy,960/tile[0]*tile[2]*mix(1,strength,tile[6]),bin);
          }
        }
      }
      const note = [
        'Undertow · Vortex arrows show the direction of transport into Bloom.',
        'Bloom · Reaction Diffusion forms bright colonies. Look for an edge to follow in Trace.',
        'Trace · Arrows run along the contours. ANGLE follows the tangent. MAG grows with the change in brightness across the edge.',
        'Shoal · Compass snaps ANGLE to '+360/steps+'° steps for ROT. MAG drives SCL, so steep edges produce larger tiles.'
      ][step];
      ctx.canvas.setAttribute('aria-label',note);
      return note;
    });
  }

  return {quarter,tidal,molten,cellular};
})();
