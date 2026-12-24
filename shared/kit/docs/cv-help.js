// Shared by panel tours and the manual search. Examples use real Rack menu actions.
(() => {
  const applies = (page, state) => Object.hasOwn(state.config.cvInputBanks, page.id);

  SCManual.registerHelp('cv-position', {
    title: 'CV input position',
    icon: '@@ICON:swap_horiz@@',
    summary: 'Move CV jacks to the left or right from the panel’s right-click menu.',
    keywords: 'right-click menu swap sides left right move jacks sockets banks optimize for connected cables',
    applies,
    render(root, state) {
      const counts = state.config.cvInputBanks;
      const count = counts[state.active.id];
      const multi = (count || Math.max(...Object.values(counts))) > 1;
      const example = multi ? 'Noise' : 'Pattern';
      const asset = key => state.assets['cv-help-' + example.toLowerCase() + '-' + key];
      const choices = [
        ['left', 'Left', 'The jacks start on the left.'],
        ['right', 'Right', 'The jacks move to the right.']
      ];
      if (multi) choices.push(['bank', 'Bank 1 → Right', 'Only the first column swaps sides.']);
      root.innerHTML = `
        <p>Right-click an empty area of the module panel and open <strong>CV input position</strong>.
        Choose <strong>Left</strong> (default) or <strong>Right</strong> to swap every paired CV jack with its knob.
        The cables stay connected and the settings stay the same.</p>
        ${multi ? '<p>' + (count ? 'This module has ' + count + ' banks. ' : '') +
          'Banks are numbered from left to right. Choose <strong>Bank 1 → Right</strong> to move just the first column.</p>' : ''}
        <div class="cv-examples">
          <figure><figcaption>Rack example · ${example} menu</figcaption>
            <button type="button" class="cv-shot" aria-haspopup="dialog"><img alt="Enlarge the ${example} CV input position menu"></button>
          </figure>
          <figure><figcaption>${example} · Follow the cable at ${multi ? 'WARP' : 'HUE'}</figcaption>
            <div class="cv-switch" role="group" aria-label="Preview jack position"></div>
            <button type="button" class="cv-shot" aria-haspopup="dialog"><img></button>
            <p aria-live="polite"></p>
          </figure>
        </div>
        <h3>Optimize for connected cables</h3>
        <p>Rack counts connected sources on each side${multi ? ' separately for each bank' : ''}. The inputs move to the side with more sources.
        Ties and empty banks keep their positions. The command runs once. Repeat it after repatching.</p>
        <p>Use Rack’s Undo to reverse the change in one step. Save the patch to remember the layout for this module.</p>`;
      const [menu, panel] = root.querySelectorAll('img');
      menu.src = asset('menu');
      for (const img of [menu, panel]) {
        img.parentElement.onclick = () => SCManual.openGallery({src: img.src, caption: img.alt.replace(/^Enlarge /, '')});
      }
      const group = root.querySelector('.cv-switch');
      for (const [key, label, note] of choices) {
        const button = document.createElement('button');
        button.type = 'button';
        button.textContent = label;
        button.onclick = () => {
          for (const other of group.children) other.setAttribute('aria-pressed', String(other === button));
          panel.src = asset(key);
          panel.alt = 'Enlarge ' + example + ' · ' + label;
          root.querySelector('[aria-live]').textContent = note;
        };
        group.append(button);
      }
      group.firstChild.click();
    }
  });

  // Match the native 270° sweep and the additive mode of evaluateCvModulation.
  function knobPicture(base, influence, live, span = null) {
    const connected = live !== null;
    const clamp = value => Math.max(0, Math.min(100, value));
    const angle = value => 135 + 2.7 * value;
    function point(value) {
      const radians = angle(value) * Math.PI / 180;
      return [52 * Math.cos(radians), 52 * Math.sin(radians)];
    }
    function arc(low, high) {
      return 'M' + point(low) + ' A52 52 0 ' + (angle(high) - angle(low) > 180 ? 1 : 0) + ' 1 ' + point(high);
    }
    const depth = Math.abs(influence);
    const [low, high] = span || [clamp(base-depth),clamp(base+depth)];
    const [x,y] = point(live);
    const label = span ? 'Base ' + Math.round(base) + '%. Live ' + Math.round(live) + '%.' : 'Base ' + base + '%. ' + (connected ?
      'Influence ' + influence + '%. Live value ' + live + '%.' : 'No CV connected.');
    return `<svg viewBox="-72 -69 144 128" role="img" aria-label="${label}">
      <path d="${arc(0,100)}" fill="none" stroke="#525762" stroke-width="9"/>
      ${connected && high > low ? `<path d="${arc(low,high)}" fill="none"
        stroke="var(--a)" stroke-width="11" stroke-linecap="round"/>` : ''}
      <circle r="37" fill="#08090b" stroke="#65676a"/>
      <circle r="32" fill="#36393f" stroke="#85888e" stroke-width="2"/>
      <g transform="rotate(${angle(base)})" fill="#fafaf8">
        <rect x="12" y="-3" width="18" height="6" rx="1"/>
        <circle cx="52" r="4.5" stroke="#111" stroke-width="2"/>
      </g>
      ${connected ? `<g transform="translate(${x} ${y})">
        <circle r="17" fill="var(--a)" opacity=".22"/>
        <circle r="10" fill="var(--a-text)" stroke="#17181a" stroke-width="4"/>
        <circle r="5" fill="#fff"/>
      </g>` : ''}
    </svg>`;
  }

  SCManual.cvDial = (base, live, span) => knobPicture(base, 0, live, span);

  function renderKnobs(root) {
    root.innerHTML = `
      <div class="row"><h3>Try the CV knob</h3><button type="button" data-reset-knobs>Reset example</button></div>
      <div class="sc-knob-demo">
        <section>
          <h3>Center · Base</h3>
          <p>Drag the center vertically. The white pointer marks the saved value. With no CV cable, the ring stays gray.</p>
          <figure><div data-knob="base"></div><figcaption>No cable · Base <strong data-value="base"></strong></figcaption></figure>
          <label>Base <input type="range" min="0" max="100" value="50" name="base"></label>
        </section>
        <section>
          <h3>Outer ring · Influence</h3>
          <p>Drag the rim vertically from −100% to +100% to set depth and direction. The colored arc shows the range. The bright dot shows the live value.</p>
          <figure><div data-knob="live"></div><figcaption>CV connected · Live <strong data-value="live"></strong></figcaption></figure>
          <label>Influence <input type="range" min="-100" max="100" value="50" name="depth"><strong data-value="depth"></strong></label>
        </section>
      </div>
      <div class="sc-cv-try">
        <h3>Try the same input with opposite settings</h3>
        <p>This example uses additive CV with a ±10 V range. Switch between +50% and −50% to reverse the response. At 0% the dot stays on the base.</p>
        <div role="group" aria-label="Influence presets">${[-50,0,50].map(n =>
          '<button type="button" data-depth="'+n+'">'+(n>0?'+':n<0?'−':'')+Math.abs(n)+'%</button>').join('')}</div>
        <label>Input CV <input type="range" min="-10" max="10" value="5" name="voltage"><strong data-value="voltage"></strong></label>
      </div>`;
    const field = name => root.querySelector('input[name="'+name+'"]');
    const presets = root.querySelectorAll('[data-depth]');
    function update() {
      const base = +field('base').value, depth = +field('depth').value, voltage = +field('voltage').value;
      const live = Math.max(0, Math.min(100, base + depth * voltage / 10));
      root.querySelector('[data-knob="base"]').innerHTML = knobPicture(base, 0, null);
      root.querySelector('[data-knob="live"]').innerHTML = knobPicture(base, depth, live);
      for (const [name,n] of Object.entries({base,depth,voltage,live})) {
        const signed = name === 'depth' || name === 'voltage';
        const text = (signed && n > 0 ? '+' : '') + (+n.toFixed(1)) + (name === 'voltage' ? ' V' : '%');
        root.querySelector('[data-value="'+name+'"]').textContent = text;
        field(name)?.setAttribute('aria-valuetext',text);
      }
      for (const button of presets) button.setAttribute('aria-pressed',String(+button.dataset.depth === depth));
    }
    for (const button of presets) button.onclick = () => {
      field('depth').value = button.dataset.depth;
      update();
    };
    // Capture on the stable wrapper because the drawing changes during a drag.
    for (const knob of root.querySelectorAll('[data-knob]')) {
      knob.onpointerdown = event => {
        if (!event.isPrimary || event.button !== 0) return;
        const svg = knob.querySelector('svg');
        const point = new DOMPoint(event.clientX,event.clientY).matrixTransform(svg.getScreenCTM().inverse());
        const radius = Math.hypot(point.x,point.y);
        if (radius > 65) return;
        const control = field(radius < 40 ? 'base' : 'depth');
        const start = +control.value;
        knob.setPointerCapture(event.pointerId);
        knob.onpointermove = move => {
          if (move.pointerId !== event.pointerId) return;
          control.value = start + Math.round((event.clientY - move.clientY) / 1.5);
          update();
        };
        knob.onlostpointercapture = () => { knob.onpointermove = null; };
      };
    }
    root.querySelector('[data-reset-knobs]').onclick = () => {
      for (const input of root.querySelectorAll('input[type="range"]')) input.value = input.defaultValue;
      update();
    };
    root.addEventListener('input',update);
    update();
  }

  SCManual.registerHelp('cv-influence', {
    title: 'Base and Influence',
    icon: '@@ICON:speed@@',
    summary: 'Drag the knob center to set the base value and the outer ring to change modulation depth and direction.',
    keywords: 'CV knob center outer ring modulation depth negative reverse pointer arc dot',
    applies,
    render: renderKnobs
  });
})();
