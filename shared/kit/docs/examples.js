// Local, keyboard-operable examples. A fresh instance is mounted on each dialog open.
(() => {
  const node = (tag, cls, text) => {
    const el = document.createElement(tag);
    if (cls) el.className = cls;
    if (text != null) el.textContent = text;
    return el;
  };

  function frame(root, kind, options) {
    const {title, hint, reset = 'Reset example'} = options;
    root.classList.add('sc-example', 'sc-ex-' + kind);
    const header = node('div', 'sc-ex-head');
    const restart = node('button', '', reset);
    restart.type = 'button';
    header.append(node('h3', '', title), restart);
    const stage = node('div', 'sc-ex-stage');
    const controls = node('div', 'sc-ex-controls');
    const note = node('div', 'sc-ex-note');
    note.setAttribute('role','status');
    root.append(header, node('p', '', hint), stage, controls, note);
    const initial = {...options.initial};
    const state = {...initial};
    const sync = [];
    let render;
    function update(patch) {
      Object.assign(state, patch);
      options.transition?.(state, patch);
      sync.forEach(fn => fn());
      const message = render(state);
      if (message !== note.textContent) note.textContent = message;
    }
    restart.onclick = () => update(initial);

    function choices(key, label, values, parent = controls) {
      const group = node('div','sc-ex-choices');
      group.setAttribute('role','group');
      group.setAttribute('aria-label', label);
      group.append(node('span','',label));
      for (const [value, name] of values) {
        const button = node('button','',name);
        button.type = 'button';
        button.dataset.choice = String(value);
        button.onclick = () => update({[key]:value});
        sync.push(() => button.setAttribute('aria-pressed',String(state[key] === value)));
        group.append(button);
      }
      parent.append(group);
      return group;
    }
    function range(key, label, min, max, unit = '', step = 1) {
      const row = node('label','sc-ex-range');
      const slider = node('input');
      Object.assign(slider,{type:'range', name:key, min, max, step});
      slider.setAttribute('aria-label',label);
      const value = node('strong');
      slider.oninput = () => update({[key]:slider.valueAsNumber});
      sync.push(() => {
        slider.value = state[key];
        value.textContent = state[key] + unit;
        slider.setAttribute('aria-valuetext',value.textContent);
      });
      row.append(node('span','',label),slider,value);
      controls.append(row);
      return slider;
    }
    return {stage,controls,state,choices,range,update,
      start(fn) { render = fn; update({}); }};
  }

  function interactiveControl(root, options) {
    return frame(root, 'control', options);
  }

  function imageComparison(root, options) {
    const ui = frame(root, 'images', options);
    const canvases = options.labels.map(label => {
      const figure = node('figure');
      const surface = node('canvas');
      surface.width = options.width;
      surface.height = options.height;
      surface.setAttribute('role','img');
      surface.setAttribute('aria-label',label);
      figure.append(surface,node('figcaption','',label));
      ui.stage.append(figure);
      return surface;
    });
    return {...ui, canvases};
  }

  function signalFlow(root, options) {
    const ui = frame(root, 'flow', options);
    const ends = options.ends.map(label => node('strong','sc-ex-end',label));
    const lanes = node('div','sc-ex-lanes');
    const paths = options.paths.map(label => {
      const lane = node('div','sc-ex-path',label);
      lanes.append(lane);
      return (active, text) => {
        lane.dataset.active = String(active);
        lane.textContent = text;
      };
    });
    ui.stage.append(ends[0],lanes,ends[1]);
    return {...ui, paths};
  }

  function stepByStep(root, options) {
    const ui = frame(root,'steps',options);
    const label = options.label || 'Step';
    ui.choices('step',label,options.steps.map((name,i) => [i,name]));
    const actions = node('div','sc-ex-actions');
    const buttons = [-1,1].map((dir,i) => {
      const button = node('button','',(options.navigation || ['Previous','Next'])[i]);
      button.type = 'button';
      button.onclick = () => ui.update({step:ui.state.step + dir});
      actions.append(button);
      return button;
    });
    ui.controls.append(actions);
    return {...ui, start(fn) {
      ui.start(state => {
        buttons[0].disabled = state.step === 0;
        buttons[1].disabled = state.step === options.steps.length - 1;
        return fn(state);
      });
    }};
  }

  SCManual.examples = {interactiveControl,imageComparison,signalFlow,stepByStep};
})();
