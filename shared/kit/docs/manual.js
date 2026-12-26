/* Signal Cult Unified Visual Manual Runtime Engine */
(function () {
  const $ = q => document.querySelector(q);
  const pageHooks = new Map();
  const actionHooks = new Map();
  const stateHooks = [];
  let cleanup;
  const panelDialog = () => $('body > dialog');

  function download(name, data, mime = 'application/json') {
    const blob = data instanceof Blob ? data : new Blob([
      typeof data === 'string' || ArrayBuffer.isView(data) || data instanceof ArrayBuffer
        ? data : window.rackJSON(data)
    ], { type: mime });
    const link = document.createElement('a');
    link.href = URL.createObjectURL(blob);
    link.download = name;
    document.body.append(link);
    link.click();
    link.remove();
    setTimeout(() => URL.revokeObjectURL(link.href), 4000);
  }

  // The range covers the full picture and also works with the keyboard.
  function comparison({src, original, alt, originalAlt = 'Original', label = 'Compare images'}) {
    return '<div class="sc-compare"><img src="' + esc(src) + '" alt="' + esc(alt) +
      '"><img class="orig" src="' + esc(original) + '" alt="' + esc(originalAlt) +
      '"><i></i><input aria-label="' + esc(label) + '" type="range" min="0" max="100" value="40"></div>';
  }

  // Keep the media URL on the media element only, including embedded offline assets.
  function visualCard({name, src, poster, note, sound = false}) {
    const title = '<b>' + esc(name) + '</b>' + (note ? '<small>' + esc(note) + '</small>' : '');
    if (poster) return '<figure class="sc-card"><video controls loop playsinline preload="none"' +
      (sound ? '' : ' muted') + ' aria-label="' + esc(name) + '" poster="' + esc(poster) +
      '" src="' + esc(src) + '"></video><figcaption>' + title + '</figcaption></figure>';
    return '<button type="button" class="sc-card" aria-haspopup="dialog"><img loading="lazy" alt="" src="' +
      esc(src) + '">' + title + '</button>';
  }

  function visualGrid(items, {pair = false} = {}) {
    return '<div class="sc-grid samples' + (pair ? ' sc-pair' : '') + '">' +
      items.map(visualCard).join('') + '</div>';
  }

  document.addEventListener('click', event => {
    const card = event.target.closest('button.sc-card');
    if (!card) return;
    const section = card.closest('.sc-guide');
    const original = section?.querySelector('[data-original]')?.src;
    const variant = section?.querySelector('[aria-pressed="true"]')?.textContent;
    const caption = card.querySelector('b').textContent + (variant ? ' · ' + variant : '');
    openGallery({src: card.querySelector('img').src, caption, original,
      label: 'Compare original with ' + caption,
      note: original ? ['Left · Original / Right · ' + caption, card.querySelector('small')?.textContent].filter(Boolean).join(' · ') : card.querySelector('small')?.textContent});
  });

  // Keep each label and its value together when the available width changes.
  function settingsRow(entries) {
    return '<dl class="sc-settings">' + entries.map(([label, value]) =>
      '<div><dt>' + esc(label) + '</dt><dd>' + esc(value) + '</dd></div>'
    ).join('') + '</dl>';
  }

  // Keep the chapter hash intact when jumping within a visual guide.
  function guideLinks(targets) {
    const links = document.createElement('div');
    links.className = 'sc-guide-links';
    for (const [label, target] of targets) {
      const button = document.createElement('button');
      button.type = 'button';
      button.textContent = label;
      button.onclick = () => {
        target.tabIndex = -1;
        target.focus({preventScroll: true});
        target.scrollIntoView({block: 'start'});
      };
      links.append(button);
    }
    return links;
  }

  function openGallery(options) {
    const {src, caption, alt = caption, original, note} = options;
    const modal = document.createElement('dialog');
    modal.className = 'sc-gallery';
    modal.setAttribute('aria-label', caption || alt || 'Preview');
    modal.innerHTML = (original ? comparison({...options, alt}) :
      '<img src="' + esc(src) + '" alt="' + esc(alt) + '">') +
      '<div class="row"><b>' + esc(caption) + '</b><button type="button">@@ICON:close@@ Close</button></div>' +
      (note ? '<p>' + esc(note) + '</p>' : '');
    modal.querySelector('button').onclick = () => modal.close();
    modal.addEventListener('close', () => modal.remove(), {once: true});
    $('#content').append(modal);
    modal.showModal();
    return modal;
  }

  function notifyState(reason) {
    const payload = { reason, page: state.active, state, $ };
    for (const fn of stateHooks) fn(payload);
    if (['page','zoom','variant','pins'].includes(reason)) {
      markerLayout.disconnect();
      document.querySelectorAll('.panel-area').forEach(area => {
        markerLayout.observe(area);
        placeNumbers(area);
      });
    }
  }

  const state = {
    config: null,
    assets: null,
    pages: [],
    active: null,
    point: 0,
    theme: 'dark',
    variant: null,
    pins: true,
    lang: 'en',
    spot: null,
  };

  function esc(s) {
    return String(s ?? '')
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;');
  }

  function narrow() {
    return window.matchMedia('(max-width:730px)').matches;
  }

  function pageLink(p, i = 0) {
    if (p.pointIds?.[i] != null) return '#' + p.id + '/' + p.pointIds[i];
    return '#' + p.id + (i ? '/' + (i + 1) : '');
  }

  function toolBtn(label, action, pressed, extraAttr = '') {
    const prefix = {
      dark: '@@ICON:dark_mode@@ ', light: '@@ICON:light_mode@@ ',
      zoom: '@@ICON:open_in_full@@ ',
      pins: state.pins ? '@@ICON:visibility_off@@ ' : '@@ICON:visibility@@ ',
    }[action] || '';
    const p = pressed === undefined ? '' : ' aria-pressed="' + String(pressed) + '"';
    return '<button type="button" data-action="' + esc(action) + '"' + p + extraAttr + '>' + prefix + esc(label) + '</button>';
  }

  function resolveImageKey(p) {
    if (!p || !p.image) return null;
    const assets = state.assets || {};
    const v = state.variant;
    const candidates = [];
    if (v && p.states && p.states.length) {
      candidates.push(p.image + '-' + v + '-' + state.theme);
      candidates.push(p.image + '-' + state.theme + '-' + v);
      candidates.push(p.image + '-' + v);
    }
    candidates.push(p.image + '-' + state.theme);
    candidates.push(p.image + '-dark');
    candidates.push(p.image + '-light');
    candidates.push(p.image);
    for (const key of candidates) {
      if (assets[key]) return key;
    }
    return null;
  }

  function hasThemePair(p) {
    if (!p || !p.image) return false;
    const assets = state.assets || {};
    const v = state.variant;
    if (v && p.states && p.states.length) {
      if (assets[p.image + '-' + v + '-dark'] && assets[p.image + '-' + v + '-light']) return true;
      if (assets[p.image + '-dark-' + v] && assets[p.image + '-light-' + v]) return true;
    }
    return Boolean(assets[p.image + '-dark'] && assets[p.image + '-light']);
  }

  function computeOverlayCoords(points, w, h) {
    const coords = points.map(pt => ({ x: pt[0], y: pt[1] }));
    const minDist = 18;
    for (let pass = 0; pass < 3; pass++) {
      for (let i = 0; i < coords.length; i++) {
        for (let j = i + 1; j < coords.length; j++) {
          const dx = coords[j].x - coords[i].x;
          const dy = coords[j].y - coords[i].y;
          const d = Math.hypot(dx, dy);
          if (d > 0.01 && d < minDist) {
            const push = (minDist - d) * 0.5;
            const nx = (dx / d) * push;
            const ny = (dy / d) * push;
            coords[i].x = Math.max(12, Math.min(w - 12, coords[i].x - nx));
            coords[i].y = Math.max(12, Math.min(h - 12, coords[i].y - ny));
            coords[j].x = Math.max(12, Math.min(w - 12, coords[j].x + nx));
            coords[j].y = Math.max(12, Math.min(h - 12, coords[j].y + ny));
          }
        }
      }
    }
    return coords;
  }

  // Keep the original hit areas. Only the numbered buttons move into the margin.
  function outsideMarks(p) {
    return (p.outsideMarkers ?? state.config.outsideMarkers ?? true) && p.pinMode !== 'rail' && p.points?.length;
  }

  function renderOutside(p) {
    const w = p.w || 360, h = p.h || 380;
    return p.points.map((pt, i) => {
      const rect = p.pinMode === 'rect' && typeof pt[2] === 'number';
      const [x, y, width, height] = rect ? pt : [pt[0], pt[1], 0, 0];
      const name = esc(pointMeta(pt).name);
      const edge = p.markerEdges?.[i];
      const style = 'left:' + 100*x/w + '%;top:' + 100*y/h + '%' +
        (rect ? ';width:' + 100*width/w + '%;height:' + 100*height/h + '%' : '');
      const attrs = ' type="button" data-index="' + i + '" title="' + name + '" aria-label="' + (i+1) + ' · ' + name + '"';
      return '<button class="hot target' + (rect ? '' : ' round') + '" data-edge="' + esc(edge || '') + '" tabindex="-1" style="' + style + '"' + attrs + '></button>' +
        '<button class="pin"' + attrs + '>' + (i+1) + '<span class="leader"></span></button>';
    }).join('');
  }

  // Sort each edge independently and push crowded groups back from the far corner.
  // Read actual positions so that zoom, responsive layouts and variant hooks agree.
  function placeNumbers(area) {
    const box = area.getBoundingClientRect();
    if (!box.width || !box.height || area.querySelector('.marks').hidden) return;
    const groups = [[], [], [], []];
    for (const target of area.querySelectorAll('.target')) {
      const r = target.getBoundingClientRect();
      const x = r.left + r.width/2 - box.left, y = r.top + r.height/2 - box.top;
      const distances = [x, box.width-x, y, box.height-y];
      const preferred = ['left','right','top','bottom'].indexOf(target.dataset.edge);
      const side = preferred >= 0 ? preferred : distances.indexOf(Math.min(...distances));
      groups[side].push({x, y, r, pin:target.nextElementSibling, pos:side < 2 ? y : x});
    }
    groups.forEach((items, side) => {
      if (!items.length) return;
      const length = side < 2 ? box.height : box.width;
      const step = Math.min(32, length / items.length);
      items.sort((a,b) => a.pos-b.pos);
      let next = step/2;
      for (const item of items) {
        item.pos = Math.max(next, item.pos);
        next = item.pos + step;
      }
      next = length - step/2;
      for (const item of items.reverse()) {
        const {pin, r, x, y} = item;
        const pos = Math.min(next, item.pos);
        next = pos-step;
        const left = side === 0 ? -17 : side === 1 ? box.width+17 : pos;
        const top = side === 2 ? -17 : side === 3 ? box.height+17 : pos;
        const size = Math.min(24, Math.floor(step)-2);
        pin.style.cssText = 'left:'+left+'px;top:'+top+'px;width:'+size+'px;height:'+size+'px;font-size:'+Math.min(12,size/2)+'px';
        const dx = x-left, dy = y-top;
        const stop = Math.min(r.width/2/Math.abs(dx), r.height/2/Math.abs(dy));
        const line = pin.firstElementChild;
        line.style.width = Math.max(0, Math.hypot(dx,dy)*(1-stop)-size/2)+'px';
        line.style.transform = 'rotate('+Math.atan2(dy,dx)+'rad) translateX('+size/2+'px)';
      }
    });
  }

  const markerLayout = new ResizeObserver(entries => {
    for (const {target} of entries) placeNumbers(target);
  });


  function renderMarks(p) {
    if (outsideMarks(p)) return renderOutside(p);
    const pts = p.points || [];
    if (!pts.length) return '';
    const w = p.w || 360;
    const h = p.h || 380;
    const mode = p.pinMode || 'overlay';

    if (mode === 'rail') {
      return pts
        .map((pt, i) => {
          const [x, y, name] = pt;
          const side = x < w * 0.5 ? 'left' : 'right';
          const topPct = (100 * y) / h;
          const xPct = (100 * x) / w;
          const leadStyle =
            side === 'left'
              ? 'left:-8px;width:calc(' + xPct + '% + 8px);top:' + topPct + '%'
              : 'left:' + xPct + '%;width:calc(' + (100 - xPct) + '% + 8px);top:' + topPct + '%';
          return (
            '<span class="rail-lead" data-lead="' + i + '" style="' + leadStyle + '"></span>' +
            '<button type="button" class="pin rail-' + side + '" data-index="' + i + '" style="top:' + topPct + '%" aria-label="' +
            (i + 1) + ' · ' + esc(name) + '" title="' + esc(name) + '">' + (i + 1) + '</button>'
          );
        })
        .join('');
    }

    if (mode === 'rect') {
      return pts
        .map((pt, i) => {
          // Format: [x, y, rw, rh, name, desc] OR fallback [x, y, name, desc]
          let x, y, rw, rh, name;
          if (typeof pt[2] === 'number' && typeof pt[3] === 'number') {
            [x, y, rw, rh, name] = pt;
          } else {
            [x, y, name] = pt;
            rw = 28;
            rh = 28;
            x -= rw / 2;
            y -= rh / 2;
          }
          const style =
            'left:' + (100 * x) / w + '%;top:' + (100 * y) / h + '%;width:' + (100 * rw) / w + '%;height:' + (100 * rh) / h + '%';
          return (
            '<button type="button" class="hot" data-index="' + i + '" style="' + style + '" aria-label="' +
            (i + 1) + ' · ' + esc(name) + '" title="' + esc(name) + '"><span class="pin">' + (i + 1) + '</span></button>'
          );
        })
        .join('');
    }

    // Default: overlay circular pins with anti-overlap fit
    const fitted = computeOverlayCoords(pts, w, h);
    return pts
      .map((pt, i) => {
        const name = typeof pt[2] === 'number' ? pt[4] : pt[2];
        const leftPct = (100 * fitted[i].x) / w;
        const topPct = (100 * fitted[i].y) / h;
        return (
          '<button type="button" class="pin" data-index="' + i + '" style="left:' + leftPct + '%;top:' + topPct +
          '%" aria-label="' + (i + 1) + ' · ' + esc(name) + '" title="' + esc(name) + '">' + (i + 1) + '</button>'
        );
      })
      .join('');
  }

  function pointMeta(pt) {
    if (typeof pt[2] === 'number' && typeof pt[3] === 'number') {
      return { name: pt[4], desc: pt[5] };
    }
    return { name: pt[2], desc: pt[3] };
  }

  function renderFigure(big = false) {
    const p = state.active;
    const imgKey = resolveImageKey(p);
    if (!imgKey) return '';
    const mode = p.pinMode || 'overlay';
    const w = p.w || 360;
    const h = p.h || 380;
    const width = p.w ? Math.round(w * (big ? 2 : 1.45)) + (mode === 'rail' ? 76 : 0) : big ? 1550 : 1200;
    const hotspots = (p.hotspots || []).map(([x,y,rw,rh,label,action,value]) =>
      '<button type="button" class="hotspot" aria-label="' + esc(label) + '" title="' + esc(label) +
      '" data-action="' + esc(action) + '" data-value="' + esc(value) + '" style="left:' +
      100*x/w + '%;top:' + 100*y/h + '%;width:' + 100*rw/w + '%;height:' + 100*rh/h + '%"></button>'
    ).join('');
    const marks = hotspots + renderMarks(p);
    let crop = '';
    if (p.crop) {
      const [x,y,cw,ch,iw,ih] = p.crop;
      crop = ' style="position:absolute;max-width:none;left:' + (-100*x/cw) + '%;top:' +
        (-100*y/ch) + '%;width:' + (100*iw/cw) + '%;height:' + (100*ih/ch) + '%"';
    }
    const sizing = (p.crop ? ';aspect-ratio:' + w + '/' + h + ';overflow:hidden' : '') +
      (p.minPanelWidth ? ';min-width:' + p.minPanelWidth + 'px' : '');
    const alt = esc(p.name + ' · ' + state.theme + (state.variant ? ' · ' + state.variant : '') + ' Rack view');
    const clip = outsideMarks(p) && p.crop;
    const inner =
      (clip ? '<div class="crop-window">' : '') +
      '<img' + (clip ? ' data-fill-crop' : '') + crop + ' alt="' + alt + '" src="' + state.assets[imgKey] + '">' +
      (clip ? '</div>' : '') +
      '<div class="marks"' + (state.pins ? '' : ' hidden') + '>' + marks + '</div>' +
      '<div class="spot-ring" hidden></div>';
    const zoomDetail = big && p.points?.length ? '<div class="detail" aria-live="polite"></div>' : '';
    if (outsideMarks(p)) {
      const min = p.minPanelWidth && w > 360 ? ';min-width:' + (p.minPanelWidth + 68) + 'px' : '';
      const ratio = p.crop ? ' style="aspect-ratio:' + w + '/' + h + '"' : '';
      return '<div class="figure outside" style="width:' + (width+68) + 'px' + min + '">' +
        '<div class="panel-area"' + ratio + '>' + inner + '</div></div>' +
        zoomDetail;
    }
    if (mode === 'rail') {
      return (
        '<div class="figure rail-mode" style="width:' + width + 'px"><div class="rail-wrap">' + inner + '</div></div>' +
        zoomDetail
      );
    }
    return (
      '<div class="figure" style="width:' + width + 'px' + sizing + '">' + inner + '</div>' +
      zoomDetail
    );
  }

  function renderBody(p) {
    if (!p.body) return '';
    if (typeof p.body === 'string') return p.body;
    const activeLang = p.body[state.lang] ? state.lang : 'en';
    const langs = Object.keys(p.body);
    const toggle =
      langs.length > 1
        ? '<div class="tools" role="group" aria-label="Language">@@ICON:language@@' +
          langs
            .map(l => toolBtn(l.toUpperCase(), 'lang', l === activeLang, ' data-lang="' + esc(l) + '"'))
            .join('') +
          '</div>'
        : '';
    return toggle + (p.body[activeLang] || '');
  }

  function renderControlsTable(p) {
    if (!p.controls || !p.controls.length) return '';
    const rows = p.controls
      .map((c, idx) => {
        const loc =
          typeof c.x === 'number' && typeof c.y === 'number'
            ? '<button type="button" data-action="spot" data-spot="' + idx + '" title="Locate on panel" aria-label="Locate on panel">@@ICON:my_location@@</button>'
            : '';
        return (
          '<tr><td>' + loc + '</td><td><strong>' + esc(c.name) + '</strong></td><td>' +
          esc(c.kind || '') + '</td><td>' + esc(c.range || '') + '</td><td>' + esc(c.desc || '') + '</td></tr>'
        );
      })
      .join('');
    return (
      '<h2>Controls &amp; sockets</h2><div class="table-wrap"><table class="ctrl-table"><thead><tr><th></th><th>Name</th><th>Type</th><th>Range</th><th>Description</th></tr></thead><tbody>' +
      rows + '</tbody></table></div>'
    );
  }

  function select(i) {
    const p = state.active;
    if (!p || !p.points || !p.points.length) return;
    const clamped = Math.max(0, Math.min(p.points.length - 1, i));
    state.point = clamped;
    document.querySelectorAll('[data-index]').forEach(b => {
      const on = Number(b.dataset.index) === clamped;
      b.classList.toggle('active', on);
      b.setAttribute('aria-pressed', String(on));
    });
    document.querySelectorAll('[data-lead]').forEach(el => {
      el.classList.toggle('active', Number(el.dataset.lead) === clamped);
    });
    const meta = pointMeta(p.points[clamped]);
    document.querySelectorAll('.detail').forEach(el => {
      el.innerHTML = '<h3><span style="color:var(--a-text)">' + (clamped + 1) + ' · </span>' + esc(meta.name) + '</h3><p>' + meta.desc + '</p>';
    });
    notifyState('select');
    // Keep the selected row visible inside long lists without moving the page.
    const active = $('#content .tour > .list > .item.active');
    if (active) {
      const list = active.parentElement;
      if (list.scrollHeight > list.clientHeight) {
        const row = active.getBoundingClientRect(), box = list.getBoundingClientRect();
        if (row.top < box.top) list.scrollTop += row.top-box.top;
        else if (row.bottom > box.bottom) list.scrollTop += row.bottom-box.bottom;
      }
    }
  }

  function showSpot(idx) {
    const p = state.active;
    if (!p || !p.controls || !p.controls[idx]) return;
    const c = p.controls[idx];
    const w = p.w || 360;
    const h = p.h || 380;
    document.querySelectorAll('.spot-ring').forEach(ring => {
      ring.style.left = (100 * c.x) / w + '%';
      ring.style.top = (100 * c.y) / h + '%';
      ring.hidden = false;
    });
    const plate = $('.plate');
    if (plate) plate.scrollIntoView({ block: 'nearest' });
  }

  // One definition per topic. Chapter controls and search open the same dialog.
  const helpTopics = new Map();
  function helpTitle(topic) {
    return typeof topic.title === 'function' ? topic.title(state) : topic.title;
  }

  function germanChapter() {
    return state.lang === 'de' && state.active?.body?.de;
  }

  function iconGuide() {
    const de = germanChapter();
    const groups = [[], []];
    for (const item of helpTopics.values()) {
      if (!item.icon) continue;
      const summary = typeof item.summary === 'function' ? item.summary(state) : item.summary;
      groups[item.lesson ? 1 : 0].push('<div><dt>' + item.icon + esc(helpTitle(item)) +
        '</dt><dd>' + esc(summary) + '</dd></div>');
    }
    const headings = de ? ['Bedienelemente', 'Patches und Anleitungen'] : ['Panel controls', 'Patches and tutorials'];
    return groups.map((items, i) => items.length ?
      (groups.every(group => group.length) ? '<h3>' + headings[i] + '</h3>' : '') +
      '<dl class="sc-icon-key">' + items.join('') + '</dl>' : '').join('');
  }

  function registerHelp(id, topic) {
    helpTopics.set(id, topic);
    if (topic.icon && !helpTopics.has('icon-guide')) {
      helpTopics.set('icon-guide', {
        title: () => germanChapter() ? 'Symbolübersicht' : 'Icon guide',
        keywords: 'panel help icons symbols legend Symbolübersicht Symbole Legende',
        html: iconGuide
      });
    }
  }

  // Authored chapter fragments can contain plain help buttons with localized labels.
  function completeInlineHelp() {
    const article = $('#content');
    const buttons = article.querySelectorAll('button[data-help]');
    if (!buttons.length) return;
    for (const button of buttons) {
      const icon = helpIcon(button.dataset.help);
      if (icon && !button.querySelector('svg')) button.insertAdjacentHTML('afterbegin', icon + ' ');
    }
    if (!article.querySelector('[data-help="icon-guide"]') && helpTopics.has('icon-guide')) {
      article.querySelector('h1')?.insertAdjacentHTML('afterend',
        '<div class="tools sc-topics">' + helpButton('icon-guide') + '</div>');
    }
  }

  function helpIcon(id) {
    return id === 'icon-guide' ? '@@ICON:info@@' : helpTopics.get(id)?.icon || '';
  }

  function helpButton(id, compact = false) {
    const topic = helpTopics.get(id);
    const title = esc(helpTitle(topic));
    const iconOnly = compact && topic.icon;
    const label = iconOnly ? ' class="sc-topic-icon" aria-label="' + title + '" title="' + title + '"' : '';
    const icon = helpIcon(id);
    return '<button type="button" aria-haspopup="dialog" data-help="' + esc(id) + '"' + label + '>' +
      icon + (iconOnly ? '' : (icon ? ' ' : '') + title) + '</button>';
  }

  let helpSerial = 0;
  function openHelp(id) {
    const topic = helpTopics.get(id);
    const modal = document.createElement('dialog');
    modal.className = 'sc-help';
    // Native close events can run after a subsequent dialog has opened.
    const titleId = 'sc-help-title-' + (++helpSerial);
    modal.setAttribute('aria-labelledby', titleId);
    modal.innerHTML = '<div class="row"><h2 id="' + titleId + '">' + helpIcon(id) + '<span>' + esc(helpTitle(topic)) + '</span>' +
      '</h2><button type="button" autofocus>@@ICON:close@@ ' + (germanChapter() ? 'Schließen' : 'Close') + '</button></div><div class="sc-help-body"></div>';
    modal.querySelector('button').onclick = () => modal.close();
    const body = modal.querySelector('.sc-help-body');
    if (topic.html) body.innerHTML = topic.html(state);
    else topic.render(body, state);
    if (topic.example) {
      const example = document.createElement("section");
      example.className = "sc-example";
      body.prepend(example);
      topic.example(example, state);
    }
    modal.addEventListener('click', event => {
      if (event.target.closest('a[href^="#"]')) modal.close();
    });
    modal.addEventListener('close', () => modal.remove(), {once: true});
    $('#content').append(modal);
    modal.showModal();
  }

  function buildTools(p) {
    if (!p.image) return '';
    const parts = [];
    if (hasThemePair(p)) {
      parts.push(toolBtn('Dark', 'dark', state.theme === 'dark'));
      parts.push(toolBtn('Light', 'light', state.theme === 'light'));
    }
    if (p.states && p.states.length) {
      if (parts.length) parts.push('<span class="sep" aria-hidden="true"></span>');
      for (const st of p.states) {
        parts.push(toolBtn(st.label, 'variant', state.variant === st.id, ' data-variant="' + esc(st.id) + '"'));
      }
    }
    if (p.points && p.points.length) {
      if (parts.length) parts.push('<span class="sep" aria-hidden="true"></span>');
      parts.push(toolBtn(state.pins ? 'Hide markers' : 'Show markers', 'pins'));
    }
    parts.push(toolBtn('Enlarge', 'zoom'));
    const icons = [], topics = [];
    for (const [id, topic] of helpTopics) {
      if (!topic.applies?.(p, state)) continue;
      if (topic.icon) icons.push(helpButton(id, true));
      else topics.push(helpButton(id));
    }
    if (icons.length) topics.unshift(...icons, helpButton('icon-guide'));
    const help = topics.length ? '<div class="tools sc-topics">' + (icons.length ? '' : '<b>How it works</b>') + topics.join('') + '</div>' : '';
    return '<div class="tools">' + parts.join('') + '</div>' + help;
  }

  function refreshFigureImage() {
    const p = state.active;
    const imgKey = resolveImageKey(p);
    if (!imgKey) return;
    document.querySelectorAll('.figure img').forEach(img => {
      img.src = state.assets[imgKey];
      img.alt = p.name + ' · ' + state.theme + (state.variant ? ' · ' + state.variant : '') + ' Rack view';
    });
  }

  function go() {
    const dialog = panelDialog();
    if (typeof cleanup === 'function') cleanup();
    cleanup = null;
    document.querySelectorAll('#content audio, #content video').forEach(el => el.pause());
    const raw = location.hash.slice(1);
    const [slug, pinStr] = raw.split('/');
    const p = (state.active = state.pages.find(x => x.id === slug) || state.pages[0]);
    const k = state.pages.indexOf(p);
    state.variant = p.states && p.states.length ? p.states[0].id : null;

    if (dialog && dialog.open) dialog.close();
    const large = $('#large');
    if (large) large.replaceChildren();
    $('#side').classList.remove('open');
    $('#results').replaceChildren();
    $('#search').value = '';
    $('nav').hidden = false;

    document.querySelectorAll('nav a').forEach(a => {
      if (a.hash === '#' + p.id) a.setAttribute('aria-current', 'page');
      else a.removeAttribute('aria-current');
    });

    const tools = buildTools(p);
    let stage = p.image ? renderFigure(false) : '';
    if (p.points && p.points.length) {
      stage =
        '<div class="tour" style="--panel-width:' + Math.max(330,Math.round((p.w || 750)*1.45)+114) + 'px">' +
        '<div class="plate">' + stage + '</div>' +
        '<div class="detail" aria-live="polite"></div><div class="list">' +
        p.points
          .map((pt, i) => '<button type="button" class="item" data-index="' + i + '"><span class="num">' + (i + 1) + '</span>' + esc(pointMeta(pt).name) + '</button>')
          .join('') +
        '</div></div>';
    }

    const productLabel = state.config.productLabel || state.config.brandTitle || 'Signal Cult';
    $('#content').innerHTML =
      '<div class="eyebrow">' + esc(productLabel) + ' &nbsp; / &nbsp; ' + String(k + 1).padStart(2, '0') + ' &nbsp; · &nbsp; ' +
      esc(p.points && p.points.length ? 'Panel tour' : p.name) + '</div>' +
      '<h1>' + esc(p.title || p.name) + '</h1>' +
      (p.lead ? '<p class="lead">' + p.lead + '</p>' : '') +
      tools +
      stage +
      (p.tryIt ? '<div class="try"><small>Try it in Rack</small><p>' + p.tryIt + '</p></div>' : '') +
      renderControlsTable(p) +
      renderBody(p);

    $('#content').classList.toggle('scroll-panel', Boolean(p.minPanelWidth));
    const navPages = state.pages.filter(x => !x.hiddenInNav);
    const navIdx = navPages.indexOf(p);
    const prev = navIdx > 0 ? navPages[navIdx - 1] : null;
    const next = navIdx >= 0 ? navPages[navIdx + 1] || navPages[0] : navPages[0];
    $('.chapter-links').innerHTML =
      (prev ? '<a href="' + pageLink(prev) + '">@@ICON:chevron_left@@ ' + esc(prev.name) + '</a>' : '<span></span>') +
      (next ? '<a href="' + pageLink(next) + '">' + esc(next.name) + ' @@ICON:chevron_right@@</a>' : '<span></span>');

    document.title = p.name + ' · ' + (state.config.titleSuffix || productLabel);

    const pinNum = p.pointIds ? p.pointIds.findIndex(id => String(id) === pinStr) + 1 : Number(pinStr);
    if (p.points && p.points.length) {
      select(pinNum >= 1 && pinNum <= p.points.length ? pinNum - 1 : 0);
    }

    const hook = pageHooks.get(p.id);
    if (hook) cleanup = hook({ page: p, state, $, path: raw.split('/').slice(1) });
    completeInlineHelp();
    notifyState('page');

    window.scrollTo(0, 0);
  }

  function closeMenu() {
    $('#side').classList.remove('open');
  }

  function runSearch(query) {
    const normalize = text => String(text).toLowerCase().normalize('NFD')
      .replace(/[\u0300-\u036f]/g, '').replace(/\s*\+\s*/g, '+').replace(/right[ -]?click/g, 'rightclick');
    const q = normalize(query.trim());
    const items = [];
    $('nav').hidden = Boolean(q);
    if (q) {
      for (const [id, topic] of helpTopics) {
        if (normalize(helpTitle(topic) + ' ' + (topic.keywords || '')).includes(q)) items.push(helpButton(id));
      }
      for (const p of state.pages) {
        if (p.hiddenInNav) continue;
        for (const hit of p.searchItems || []) {
          if (normalize(hit.label + ' ' + (hit.keywords || '')).includes(q)) {
            const suffix = hit.path == null ? '' : '/' + hit.path;
            items.push('<a href="#' + esc(p.id + suffix) + '">' + esc(hit.label) + '</a>');
          }
        }
        const bodyText = typeof p.body === 'string' ? p.body : Object.values(p.body || {}).join(' ');
        const hay = [p.name, p.title, p.lead, bodyText, p.tryIt, p.keywords].join(' ').toLowerCase();
        if (normalize(hay).includes(q)) {
          items.push('<a href="' + pageLink(p) + '">' + esc(p.name) + '</a>');
        }
        (p.points || []).forEach((pt, i) => {
          const m = pointMeta(pt);
          if (normalize(m.name + ' ' + m.desc).includes(q)) {
            items.push('<a href="' + pageLink(p, i) + '">' + esc(p.name) + ' · ' + esc(m.name) + '</a>');
          }
        });
        (p.controls || []).forEach(c => {
          if ((c.name + ' ' + (c.desc || '') + ' ' + (c.range || '')).toLowerCase().includes(q)) {
            items.push('<a href="' + pageLink(p) + '">' + esc(p.name) + ' · ' + esc(c.name) + '</a>');
          }
        });
      }
    }
    const hint = state.config.searchEmptyHint || 'Try a module or control name.';
    $('#results').innerHTML = items.join('') || (q ? '<p>No results. ' + esc(hint) + '</p>' : '');
  }

  function boot() {
    state.config = window.SC_MANUAL_CONFIG || { pages: [] };
    state.assets = window.SC_MANUAL_ASSETS || {};
    const creditsTpl = $('#credits');
    state.pages = (state.config.pages || []).slice();
    if (creditsTpl && !state.pages.some(p => p.id === 'credits')) {
      state.pages.push({
        id: 'credits',
        name: 'Credits & licenses',
        hiddenInNav: true,
        body: creditsTpl.innerHTML,
      });
    }

    $('nav').innerHTML = state.pages
      .filter(p => !p.hiddenInNav)
      .map(p => (p.group ? '<b>' + esc(p.group) + '</b>' : '') + '<a href="#' + esc(p.id) + '">' + esc(p.name) + '</a>')
      .join('');

    const dialog = panelDialog();
    $('#menu').onclick = () => {
      $('#side').classList.add('open');
      $('#search').focus();
    };
    $('#close').onclick = closeMenu;
    $('#dismiss').onclick = () => dialog.close();
    $('#scale').onclick = () => {
      const el = $('#large .figure');
      if (!el) return;
      const more = !el.style.maxWidth;
      const p = state.active;
      const railExtra = (p.pinMode || 'overlay') === 'rail' ? 76 : outsideMarks(p) ? 68 : 0;
      el.style.maxWidth = more ? 'none' : '';
      el.style.width = more ? (p.w ? p.w * 3 + railExtra : 1850) + 'px' : (p.w ? p.w * 2 + railExtra : 1550) + 'px';
      $('#scale').innerHTML = more ? '@@ICON:fit_screen@@ Fit to window' : '@@ICON:zoom_in@@ Zoom in';
      if (!more) dialog.scrollTo(0, 0);
    };

    document.addEventListener('input', e => {
      if (!e.target.matches('.sc-compare > input')) return;
      const wrap = e.target.parentNode;
      wrap.querySelector('.orig').style.clipPath = 'inset(0 ' + (100 - e.target.value) + '% 0 0)';
      wrap.querySelector('i').style.left = e.target.value + '%';
    });

    document.addEventListener('click', e => {
      const a = e.target.closest('a');
      if (a && a.hash && a.hash === location.hash && (a.getAttribute('href') || '').startsWith('#')) {
        go();
      }
      const b = e.target.closest('button');
      if (!b) return;

      if (b.dataset.help) return openHelp(b.dataset.help);
      if (b.hasAttribute('data-index')) {
        select(Number(b.dataset.index));
        history.replaceState(null, '', pageLink(state.active, state.point));
        if (!dialog.open) {
          if (narrow() && b.classList.contains('item')) {
            const plate = $('.plate');
            if (plate) plate.scrollIntoView({ block: 'start' });
          } else {
            const det = $('.detail');
            if (det) det.scrollIntoView({ block: 'nearest' });
          }
        } else {
          const ldet = $('#large .detail');
          if (ldet) ldet.scrollIntoView({ block: 'nearest' });
        }
        return;
      }

      const act = b.dataset.action;
      if (!act) return;

      if (act === 'dark' || act === 'light') {
        state.theme = act;
        refreshFigureImage();
        for (const t of ['dark', 'light']) {
          const btn = $('[data-action="' + t + '"]');
          if (btn) btn.setAttribute('aria-pressed', String(t === state.theme));
        }
        notifyState('theme');
        return;
      }
      if (act === 'variant') {
        state.variant = b.dataset.variant;
        refreshFigureImage();
        document.querySelectorAll('[data-action="variant"]').forEach(btn => {
          btn.setAttribute('aria-pressed', String(btn.dataset.variant === state.variant));
        });
        notifyState('variant');
        return;
      }
      if (act === 'pins') {
        state.pins = !state.pins;
        document.querySelectorAll('.marks').forEach(m => (m.hidden = !state.pins));
        b.innerHTML = state.pins ? '@@ICON:visibility_off@@ Hide markers' : '@@ICON:visibility@@ Show markers';
        notifyState('pins');
        return;
      }
      if (act === 'zoom') {
        $('#large').innerHTML = renderFigure(true);
        $('#scale').innerHTML = '@@ICON:zoom_in@@ Zoom in';
        select(state.point);
        dialog.showModal();
        dialog.scrollTo(0, 0);
        notifyState('zoom');
        return;
      }
      if (act === 'lang') {
        state.lang = b.dataset.lang || 'en';
        go();
        return;
      }
      if (act === 'spot') {
        showSpot(Number(b.dataset.spot));
        return;
      }
      if (actionHooks.has(act)) {
        actionHooks.get(act)(b, state);
      }
    });

    document.addEventListener('keydown', e => {
      if (document.querySelector('dialog[open]')) return;
      if (e.key === 'Escape') closeMenu();
      if (e.key === '/' && document.activeElement.tagName !== 'INPUT' && document.activeElement.tagName !== 'TEXTAREA') {
        e.preventDefault();
        if (window.matchMedia('(max-width:1050px)').matches) $('#side').classList.add('open');
        $('#search').focus();
      }
    });

    $('#search').oninput = e => runSearch(e.target.value);
    $('#search').onkeydown = e => {
      if (e.key === 'Enter') {
        const first = $('#results a, #results [data-help]');
        if (first) first.click();
      }
    };

    window.addEventListener('hashchange', go);
    go();
  }

  window.SCManual = {
    boot,
    comparison,
    openGallery,
    visualCard, visualGrid, guideLinks, settingsRow,
    download,
    go,
    select,
    getState: () => state,
    helpButton,
    registerHelp,
    registerPageHook: (pageId, fn) => pageHooks.set(pageId, fn),
    registerAction: (actionName, fn) => actionHooks.set(actionName, fn),
    registerStateHook: fn => stateHooks.push(fn),
  };
})();
