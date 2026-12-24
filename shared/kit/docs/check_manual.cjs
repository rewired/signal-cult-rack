#!/usr/bin/env node
/**
 * Signal Cult Unified Visual Manual QA Gate (Playwright).
 *
 * Verifies both lightweight web builds (--site <dir>) and self-contained offline HTML (--offline <file>)
 * at 390px (mobile) and 1440px (desktop):
 *  - Zero console/page errors and zero external network requests in offline mode
 *  - Zero horizontal overflow across every chapter
 *  - Text and control geometry at 320, 390, 761, 1051 and 1440 px, including disclosures
 *  - Chapter images decode and intersect their clipping containers, including lazy previews
 *  - Local downloads, internal chapter targets and unique element IDs
 *  - Every Dark/Light/State panel image decodes cleanly
 *  - Every numbered marker clicks, syncs with the control list, and stays within panel bounds
 *  - Hide/Show markers toggle, <dialog> zoom lightbox, search, deep-link, and Signal Cult home back-link
 *  - Optional plugin-specific checks via --extra <path/to/check-extra.cjs>
 */
const assert = require('node:assert/strict');
const checkContent = require('./check_content.cjs');
const checkLayout = require('./check_layout.cjs');
const registry = require('./products.json');
const fs = require('node:fs');
const http = require('node:http');
const path = require('node:path');
const { pathToFileURL } = require('node:url');

function loadPlaywright() {
  for (const name of ['playwright', 'playwright-core']) {
    try {
      return require(name);
    } catch (_) {}
  }
  throw new Error(
    'Playwright not found. Install playwright or playwright-core (or set NODE_PATH to a directory containing it).'
  );
}

function findBrowserExe() {
  if (process.env.BROWSER_EXE && fs.existsSync(process.env.BROWSER_EXE)) return process.env.BROWSER_EXE;
  const candidates = [
    'C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe',
    'C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe',
    'C:\\Program Files\\Microsoft\\Edge\\Application\\msedge.exe',
    '/usr/bin/chromium',
    '/usr/bin/chromium-browser',
    '/usr/bin/google-chrome',
  ];
  return candidates.find(p => fs.existsSync(p));
}

function parseArgs(argv) {
  const args = { viewports: [390, 1440] };
  for (let i = 2; i < argv.length; i++) {
    const k = argv[i];
    if (k === '--site') args.site = argv[++i];
    else if (k === '--offline') args.offline = argv[++i];
    else if (k === '--extra') args.extra = argv[++i];
    else if (k === '--search') args.search = argv[++i];
    else if (k === '--min-img-height') args.minImgHeight = Number(argv[++i]);
    else if (k === '--full') args.full = true;
  }
  if (!args.site && !args.offline) {
    throw new Error('Usage: node check_manual.cjs [--site <dir>] [--offline <file.html>] [--extra <extra.cjs>] [--full]');
  }
  return args;
}

const MIME = {
  '.html': 'text/html; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.js': 'application/javascript; charset=utf-8',
  '.png': 'image/png',
  '.webp': 'image/webp',
  '.jpg': 'image/jpeg',
  '.svg': 'image/svg+xml',
  '.ttf': 'font/ttf',
  '.wav': 'audio/wav',
  '.flac': 'audio/flac',
  '.ogg': 'audio/ogg',
  '.webm': 'video/webm',
  '.json': 'application/json',
};

function startStaticServer(rootDir) {
  return new Promise(resolve => {
    const server = http.createServer((req, res) => {
      const clean = (req.url || '/').split('?')[0];
      let filePath = path.join(rootDir, clean === '/' ? 'index.html' : clean);
      if (fs.existsSync(filePath) && fs.statSync(filePath).isDirectory()) {
        filePath = path.join(filePath, 'index.html');
      }
      if (!fs.existsSync(filePath)) {
        res.writeHead(404);
        res.end('Not found');
        return;
      }
      const ext = path.extname(filePath).toLowerCase();
      res.writeHead(200, { 'Content-Type': MIME[ext] || 'application/octet-stream' });
      fs.createReadStream(filePath).pipe(res);
    });
    server.listen(0, '127.0.0.1', () => {
      const addr = server.address();
      resolve({ server, url: `http://127.0.0.1:${addr.port}/` });
    });
  });
}

async function verifyLayout(page, context, width) {
  const check = async (size, state) => {
    const issues = await page.evaluate(checkLayout);
    assert.deepEqual(issues, [], context + ' ' + state + ' @' + size + 'px\n' + issues.join('\n'));
  };
  await check(width, 'default');
  const closed = await page.evaluate(() => {
    const disclosures = document.querySelectorAll('article details:not([open])');
    for (const el of disclosures) {
      el.dataset.qaOpened = '';
      el.open = true;
    }
    return disclosures.length;
  });
  try {
    if (closed) await check(width, 'expanded');
    // Keep the full interaction suite at its original two widths.
    if (width === 390) {
      for (const size of [320, 761, 1051]) {
        await page.setViewportSize({width:size, height:900});
        await check(size, 'layout');
      }
    }
  } finally {
    if (closed) await page.evaluate(() => {
      for (const el of document.querySelectorAll('details[data-qa-opened]')) {
        el.open = false;
        delete el.dataset.qaOpened;
      }
    });
    if (page.viewportSize().width !== width) await page.setViewportSize({width, height:900});
  }
}

// Run once per illustrated topic, in both offline and site checks.
async function checkHelpExample(dialog, key) {
  if (!['sockets','sharing','cables','example-patches','modulation','fields','attributes','voice-focus','counters','locks','camera','assign','wiring','depth'].includes(key)) return;
  const demo = dialog.locator('.sc-example');
  assert.equal(await demo.count(), 1, key);
  const choice = value => demo.locator('[data-choice="'+value+'"]').click();
  const range = name => demo.locator('input[name="'+name+'"]');
  const stage = demo.locator('.sc-ex-stage');
  const initial = await stage.innerText();
  if (key === 'example-patches') {
    await choice('scenes');
    assert.match(await stage.innerText(),/RUN \/ RST/);
    assert.match(await stage.innerText(),/Audio 2/);
    await choice('pattern');
    assert.match(await stage.innerText(),/Shift\+6/);
    assert.match(await stage.innerText(),/Monitor/);
    assert.doesNotMatch(await stage.innerText(),/RUN/);
  } else if (key === 'sockets') {
    const ring = stage.locator('circle');
    const knob = await ring.getAttribute('cx');
    await choice('jack');
    assert.notEqual(await ring.getAttribute('cx'),knob);
    assert.match(await demo.locator('.sc-ex-note').innerText(),/input/);
  } else if (key === 'cables') {
    await choice('mask');
    assert.match(await stage.innerText(),/MASK/);
    assert.equal(await stage.locator('svg g rect[width="3"]').count(),4);
    await choice('image');
    assert.equal(await stage.locator('svg g rect[width="7"]').count(),4);
  } else if (key === 'sharing') {
    for (const [platform,protocol] of [['mac','Syphon'],['linux','PipeWire'],['win','Spout']]) {
      await choice(platform);
      assert.ok((await stage.innerText()).includes(protocol));
    }
  } else if (key === 'modulation') {
    const readings = demo.locator('.sc-frequency strong');
    assert.deepEqual(await readings.allTextContents(), ['31.55 cycles','15.05 cycles']);
    await range('depth').press('Home');
    assert.deepEqual(await readings.allTextContents(), ['24.50 cycles','8.00 cycles']);
    await range('base').press('End');
    assert.deepEqual(await readings.allTextContents(), ['24.50 cycles','48.00 cycles']);
  } else if (key === 'fields') {
    const image = () => stage.locator('canvas').last().evaluate(c=>c.toDataURL());
    const first = await image();
    await choice('Multiply');
    const multiplied = await image();
    assert.ok(first !== multiplied, 'Multiply must change the mosaic');
    await choice('Replace');
    assert.ok(multiplied !== await image(), 'Replace must change the mosaic');
    assert.equal(await demo.locator('button:disabled').count(),2);
    await range('depth').press('Home');
    const base = await image();
    await choice('Add');
    assert.ok(base === await image(), 'Zero depth must preserve the base MIX');
  } else if (key === 'attributes') {
    const coords = () => stage.locator('circle').evaluateAll(nodes=>nodes.map(el=>el.getAttribute('cy')));
    await choice('Random');
    const random = await coords();
    assert.equal(random.length,8);
    await choice('Selection');
    const selection = await coords();
    assert.equal(selection[0],selection[7]);
    assert.notEqual(selection[0],selection[3]);
    await choice('Random');
    assert.deepEqual(await coords(),random);
    await choice('Modulate CV');
    assert.equal(new Set(await coords()).size,1);
    await range('cv').press('End');
    assert.ok(new Set(await coords()).size>1);
  } else if (key === 'voice-focus') {
    await demo.locator('.sc-voice-dots button').first().click();
    assert.match(await stage.innerText(),/Focus · Voice 1/);
    await choice('2');
    assert.equal(await stage.locator('.is-hidden').count(),3);
    await demo.locator('.sc-ex-actions button').last().click();
    assert.equal(await stage.locator('.is-hidden').count(),0);
  } else if (key === 'locks') {
    const mask = stage.locator('.sc-mask-current strong');
    const original = await mask.innerText();
    await choice('true');
    await choice('1');
    assert.equal(await mask.innerText(),original);
    assert.match(await stage.innerText(),/768/);
    await choice('false');
    assert.equal(await mask.innerText(),original);
    await choice('1');
    assert.notEqual(await mask.innerText(),original);
  } else if (key === 'camera') {
    const videos = stage.locator('video');
    assert.equal(await videos.count(),2);
    const play = demo.locator('.sc-ex-controls > button');
    for (const [scene,pair] of [['Fractal',0],['DistanceField3D',1]]) {
      await choice(scene);
      await choice(pair);
      await play.click();
      await dialog.page().waitForFunction(()=>[...document.querySelectorAll('.sc-path-pair video')].every(v=>!v.paused && v.currentTime>.1 && v.videoWidth>0));
      await play.click();
      await range('phase').fill('50');
      await dialog.page().waitForFunction(()=>[...document.querySelectorAll('.sc-path-pair video')].every(v=>v.paused && !v.seeking && Math.abs(v.currentTime-1.5)<.055));
    }
  } else if (key === 'assign') {
    const row=stage.locator('.sc-assign-panel button').nth(2);
    await row.click();
    await stage.locator('.sc-arm').click();
    await stage.locator('.sc-editor input').press('ArrowRight');
    assert.equal(await row.innerText(),'Cutoff');
    await row.click();
    await stage.locator('.sc-arm').click();
    await stage.locator('.sc-editor button').click();
    const search=stage.locator('input[type=search]');
    await search.fill('reso');
    await search.press('Enter');
    assert.equal(await row.innerText(),'Resonance');
  } else if (key === 'wiring') {
    const graph=stage.locator('svg');
    const voice = i=>demo.locator('[aria-label="Track"] button').nth(i).click();
    await voice(3);
    assert.match(await graph.getAttribute('aria-label'),/Saw \+ Saw to MIX to VCF LPF/);
    await choice('Audio');
    assert.equal(await stage.locator('.sc-ex-path:visible').count(),1);
    await voice(5);
    assert.doesNotMatch(await graph.getAttribute('aria-label'),/VCF/);
    await voice(0);
    await demo.locator('[aria-label="Patch"] button').nth(1).click();
    assert.match(await graph.getAttribute('aria-label'),/Triangle/);
  } else if (key === 'depth') {
    await choice('120');
    assert.deepEqual(await stage.locator('strong').allTextContents(),['375 ms','250 ms']);
    await range('bpm').fill('100');
    assert.deepEqual(await stage.locator('strong').allTextContents(),['450 ms','300 ms']);
  } else {
    const lanes = demo.locator('.sc-ex-path');
    for (const [sync,rx] of [[true,false],[true,true],[false,false],[false,true]]) {
      for (const [index,value] of [sync,rx].entries())
        await demo.locator('.sc-ex-choices').nth(index).locator('[data-choice="'+value+'"]').click();
      assert.match(await lanes.first().innerText(),sync?/LINK 1/:/LINK OFF/);
      assert.match(await lanes.last().innerText(),rx?/RX 1/:/RX 0/);
    }
  }
  await demo.locator('.sc-ex-head button').click();
  assert.equal(await stage.innerText(),initial);
  assert.ok(await dialog.evaluate(el=>el.scrollWidth<=el.clientWidth+1),key+' overflow');
}

async function verifyTargetViewport(browser, label, targetUrl, isOfflineFile, width, args, extraFn, fullMarkers) {
  const context = await browser.newContext({ viewport: { width, height: 900 } });
  const page = await context.newPage();
  const errors = [];
  page.on('console', msg => {
    if (msg.type() === 'error') errors.push(msg.text());
  });
  if (!isOfflineFile) await page.route(/^https?:/, route =>
    route.request().url().startsWith(targetUrl) ? route.continue() : route.abort());
  page.on('pageerror', err => errors.push('pageerror: ' + err.message));
  page.on('request', req => {
    const u = req.url();
    if (isOfflineFile) {
      if (u.startsWith('http') || (u.startsWith('file:') && req.resourceType() !== 'document')) {
        errors.push('offline external request: ' + u);
      }
    } else if (u.startsWith('http') && !u.startsWith(targetUrl)) {
      errors.push('unexpected external request: ' + u);
    }
  });
  page.on('response', res => {
    if (res.status() >= 400) errors.push(`HTTP ${res.status()} ${res.url()}`);
  });
  if (isOfflineFile) await context.setOffline(true);
  page.setDefaultTimeout(5000);

  // Embedded media can make a standalone manual hundreds of MB.
  await page.goto(targetUrl, {timeout: isOfflineFile ? 60000 : 30000});
  await page.waitForSelector('article h1');
  await page.evaluate(() => document.fonts.ready);

  // Check Signal Cult landing page back-link is present and visible (in header on both desktop & mobile)
  const homeHref = (!isOfflineFile && process.env.SC_PAGES_HOME) || process.env.SC_PAGES_SOURCE_HOME || registry.homeUrl;
  const headerHome = page.locator(`header a[href="${homeHref}"]`);
  assert.ok((await headerHome.count()) >= 1, `${label} missing header back-link to ${homeHref}`);
  assert.ok(await headerHome.first().isVisible(), `${label} header back-link not visible at ${width}px`);

  const pageIds = await page.evaluate(() => window.SCManual.getState().pages.map(p => p.id));
  const banks = await page.evaluate(() => window.SCManual.getState().config.cvInputBanks || {});
  for (const id of Object.keys(banks)) assert.ok(pageIds.includes(id), 'Missing CV panel ' + id);
  const testedBanks = new Set();
  const testedIcons = new Set();
  let totalMarkers = 0;

  for (const id of pageIds) {
    await page.goto(targetUrl + '#' + id);
    await page.waitForFunction(expected => window.SCManual.getState().active?.id === expected, id);

    const toolbar = page.locator('article .sc-topics');
    const icons = toolbar.locator('.sc-topic-icon');
    const guide = toolbar.locator('[data-help="icon-guide"]');
    const iconIds = await icons.evaluateAll(els => els.map(el => el.dataset.help));
    const hasHelp = await page.locator('article [data-help]:not([data-help="icon-guide"])').count();
    assert.equal(await guide.count(), hasHelp ? 1 : 0, label + ' icon guide on ' + id);
    if (id === 'DistanceField') {
      assert.deepEqual(iconIds, ['cv-position','cv-influence','sockets','modulation','fields']);
    }
    if (iconIds.some(key => !testedIcons.has(key))) {
      const dialog = page.locator('dialog.sc-help');
      const url = page.url();
      await guide.click();
      assert.equal(await dialog.locator(':scope > .row h2 svg').count(),1);
      assert.ok(await dialog.locator('button[autofocus]').evaluate(el=>el===document.activeElement));
      const names = await dialog.locator('.sc-icon-key dt').allTextContents();
      assert.equal(new Set(names).size, names.length);
      assert.ok(await dialog.evaluate(el => el.scrollWidth <= el.clientWidth + 1));
      await page.keyboard.press('Escape');
      await dialog.waitFor({state:'detached'});
      for (const icon of await icons.all()) {
        const key = await icon.getAttribute('data-help');
        const title = await icon.getAttribute('aria-label');
        assert.ok(title && names.includes(title));
        assert.equal(await icon.getAttribute('title'), title);
        assert.ok(await icon.locator('svg').evaluate(el => el.getBBox().width > 0));
        if (testedIcons.has(key)) continue;
        testedIcons.add(key);
        await icon.focus();
        await icon.press('Enter');
        assert.equal((await dialog.locator('h2').first().innerText()).trim(), title);
        const heading = dialog.locator(':scope > .row h2');
        assert.equal(await heading.locator('svg').innerHTML(),await icon.locator('svg').innerHTML());
        assert.ok(await dialog.evaluate(el=>el.scrollWidth <= el.clientWidth+1),key);
        await checkHelpExample(dialog, key);
        await page.keyboard.press('Escape');
        await dialog.waitFor({state:'detached'});
        assert.ok(await icon.evaluate(el => el === document.activeElement));
      }
      assert.equal(page.url(), url);
    }
    if (['Pattern','scenes'].includes(id) && await page.locator('article [data-help="example-patches"]').count()) {
      await page.locator('article [data-help="example-patches"]').first().click();
      const dialog=page.locator('dialog.sc-help');
      await checkHelpExample(dialog,'example-patches');
      await page.keyboard.press('Escape');
      await dialog.waitFor({state:'detached'});
    }
    if (['scenes','canon','response'].includes(id) && pageIds.includes('relay')) {
      for (const topic of ['wiring','depth']) {
        await page.locator('article [data-help="'+topic+'"]').first().click();
        const dialog=page.locator('dialog.sc-help');
        await checkHelpExample(dialog,topic);
        await page.keyboard.press('Escape');
        await dialog.waitFor({state:'detached'});
      }
    }
    const count = banks[id];
    const trigger = page.locator('article .tools [data-help="cv-position"]');
    assert.equal(await trigger.count(), count ? 1 : 0, label + ' CV help on ' + id);
    if (count && !testedBanks.has(count > 1)) {
      testedBanks.add(count > 1);
      const url = page.url();
      await trigger.click();
      const modal = page.locator('dialog.sc-help');
      const choices = modal.locator('.cv-switch button');
      assert.equal(await choices.count(), count > 1 ? 3 : 2);
      if (count > 1) assert.ok((await modal.innerText()).includes(count + ' banks'));
      for (const choice of await choices.all()) {
        await choice.click();
        assert.equal(await choice.getAttribute('aria-pressed'), 'true');
        await modal.evaluate(el => Promise.all([...el.querySelectorAll('img')].map(img => img.decode())));
        assert.ok(await modal.evaluate(el => el.scrollWidth <= el.clientWidth + 1));
      }
      await modal.locator('.cv-shot').first().click();
      await page.locator('dialog.sc-gallery[open]').waitFor();
      await page.keyboard.press('Escape');
      await page.locator('dialog.sc-gallery').waitFor({state:'detached'});
      await page.keyboard.press('Escape');
      await modal.waitFor({state:'detached'});
      assert.ok(await trigger.evaluate(el => el === document.activeElement));
      await page.locator('.tools [data-help="cv-influence"]').click();
      assert.equal(await modal.locator('[data-knob] svg').count(), 2);
      for (const [depth, live] of [[-50,25],[0,50],[50,75]]) {
        await modal.locator('[data-depth="' + depth + '"]').click();
        assert.equal(await modal.locator('[data-value=base]').innerText(), '50%');
        assert.equal(await modal.locator('[data-value=live]').innerText(), live + '%');
      }
      await modal.locator('[name=base]').press('Home');
      await modal.locator('[name=voltage]').press('End');
      await modal.locator('[data-depth="-50"]').click();
      await modal.locator('[data-reset-knobs]').press('Enter');
      assert.deepEqual(await modal.locator('input[type=range]').evaluateAll(els=>els.map(el=>el.value)),['50','50','5']);
      assert.equal(await modal.locator('[data-value=live]').innerText(),'75%');
      assert.ok(await modal.evaluate(el => el.scrollWidth <= el.clientWidth + 1));
      await modal.locator('button').first().click();
      await modal.waitFor({state:'detached'});
      assert.equal(page.url(), url);
    }

    const languages = await page.locator('article [data-action="lang"]').evaluateAll(buttons =>
      buttons.map(b => b.dataset.lang));
    for (const lang of languages.length ? languages : [null]) {
      if (lang) await page.locator('article [data-action="lang"][data-lang="' + lang + '"]').click();
      const ctx = label + ' #' + id + (lang ? '/' + lang : '') + ' @' + width;
      const {files, problems} = await page.evaluate(checkContent);
      assert.deepEqual(problems, [], ctx);
      await verifyLayout(page, label + ' #' + id + (lang ? '/' + lang : ''), width);
      for (const url of files) {
        assert.ok(!isOfflineFile, ctx + ' must embed ' + url);
        assert.ok(url.startsWith(targetUrl), ctx + ' invalid URL ' + url);
        const filename = path.resolve(args.site, decodeURIComponent(new URL(url).pathname.slice(new URL(targetUrl).pathname.length)));
        assert.ok(filename.startsWith(path.resolve(args.site) + path.sep), ctx + ' invalid file ' + url);
        const stat = fs.statSync(filename, {throwIfNoEntry:false});
        assert.ok(stat && stat.isFile() && stat.size > 0, ctx + ' missing or empty ' + url);
      }
    }

    const figCount = await page.locator('article .figure').count();
    if (figCount) {
      const tour = page.locator('article .tour');
      if (await tour.count()) {
        assert.ok(await tour.evaluate(el => {
          const panel = el.querySelector(':scope > .plate')?.getBoundingClientRect();
          const list = el.querySelector(':scope > .list')?.getBoundingClientRect();
          const help = el.querySelector(':scope > .detail')?.getBoundingClientRect();
          if (!panel || !list || !help?.height) return false;
          if (innerWidth <= 850) return panel.bottom <= help.top && help.bottom <= list.top;
          return panel.right <= list.left && list.bottom <= help.top &&
            Math.abs(list.left-help.left) < 1 && Math.abs(list.right-help.right) < 1 &&
            (!el.querySelector('.item:nth-child(2)') || el.querySelector('.item:nth-child(2)').offsetTop === el.querySelector('.item').offsetTop);
        }), label+' #'+id+' misplaced panel help at '+width+'px');
      }
      async function checkMargins(root) {
        const outside = page.locator(root+' .panel-area, '+root+' .rail-wrap');
        if (await outside.count()) {
          await page.evaluate(() => new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve))));
          assert.ok(await outside.evaluate(area => {
            const b = area.getBoundingClientRect();
            const pins = [...area.querySelectorAll('.pin')].map(pin=>pin.getBoundingClientRect());
            return pins.length && pins.every((a,i)=>a.width >= 16 &&
              (a.right<=b.left || a.left>=b.right || a.bottom<=b.top || a.top>=b.bottom) &&
              pins.slice(i+1).every(r=>a.right<=r.left || a.left>=r.right || a.bottom<=r.top || a.top>=r.bottom));
          }), label+' #'+id+' marker overlaps the panel or another marker at '+width+'px');
        }
      }
      const themes = [];
      for (const t of ['light', 'dark']) {
        if (await page.locator(`article [data-action="${t}"]`).count()) themes.push(t);
      }
      if (!themes.length) themes.push(null);

      const variants = await page.locator('article [data-action="variant"]').evaluateAll(els =>
        els.map(el => el.dataset.variant)
      );
      const variantList = variants.length ? variants : [null];

      for (const variant of variantList) {
        if (variant) await page.locator(`article [data-action="variant"][data-variant="${variant}"]`).click();
        for (const theme of themes) {
          if (theme) await page.locator(`article [data-action="${theme}"]`).click();
          await page.locator('article .figure img').evaluate(img => img.decode());
          const natH = await page.locator('article .figure img').evaluate(img => img.naturalHeight);
          const minH = args.minImgHeight || 100;
          assert.ok(natH >= minH, `${label} #${id} decoded image height ${natH} < ${minH}`);

          const marks = page.locator('article .marks [data-index]:not(.target)');
          await checkMargins('article');
          const n = await marks.count();
          const clickLimit = fullMarkers ? n : Math.min(n, 1);
          for (let i = 0; i < clickLimit; i++) {
            const m = marks.nth(i);
            await m.click();
            const selection = await page.evaluate(() => {
              const item = document.querySelector('article .tour .item.active');
              const help = document.querySelector('article .tour > .detail');
              if (!item || !help) return null;
              const name = item.textContent.slice(item.querySelector('.num').textContent.length).trim();
              const title = help.querySelector('h2,h3')?.textContent.trim();
              const text = help.querySelector('p')?.textContent.trim();
              return {index: Number(item.dataset.index), valid: !!name && !!title?.endsWith(name)
                && !!text && text !== name && !/^(undefined|null|TODO|TBD)$/i.test(text)};
            });
            assert.deepEqual(selection, {index: i, valid: true}, label+' #'+id+' explanation '+(i+1));
            const inBounds = await m.evaluate(el => {
              const r = el.getBoundingClientRect();
              const fig = el.closest('.figure').getBoundingClientRect();
              return r.left >= fig.left - 2 && r.right <= fig.right + 2 && r.top >= fig.top - 2 && r.bottom <= fig.bottom + 2;
            });
            assert.ok(inBounds, `${label} #${id} marker ${i + 1} out of figure bounds at ${width}px`);
            totalMarkers++;
          }
        }
      }

      if (await page.locator('article .marks [data-index]').count()) {
        await page.locator('article .item').first().click();
        await page.locator('article [data-action="pins"]').click();
        assert.equal(await page.locator('article .marks [data-index]').first().isVisible(), false);
        await page.locator('article [data-action="pins"]').click();
        assert.equal(await page.locator('article .marks [data-index]').first().isVisible(), true);
      }

      await page.locator('article [data-action="zoom"]').click();
      assert.equal(await page.locator('body > dialog').evaluate(d => d.open), true);
      await checkMargins('dialog');
      await page.locator('#scale').click();
      await checkMargins('dialog');
      await page.locator('#scale').click();
      await page.locator('#dismiss').click();
    }
  }

  // Search + drawer check
  if (width <= 1050) await page.locator('#menu').click();
  const searchQuery =
    args.search ||
    (await page.evaluate(() => {
      const p = window.SCManual.getState().pages.find(x => x.points && x.points.length);
      if (p) return typeof p.points[0][2] === 'number' ? p.points[0][4] : p.points[0][2];
      return window.SCManual.getState().pages[0].name;
    }));
  await page.fill('#search', searchQuery);
  const firstHit = page.locator('#results a').first();
  assert.ok((await firstHit.count()) >= 1, `${label} search for "${searchQuery}" returned 0 results`);
  await firstHit.click();

  if (extraFn) {
    await extraFn({ page, label, targetUrl, width, isOfflineFile, assert });
  }

  assert.deepEqual(errors, [], `${label} (${width}px) errors: ${errors.join('; ')}`);
  console.log(`PASS ${label} @${width}px (${pageIds.length} pages, ${totalMarkers} markers${fullMarkers ? '' : ' sampled'}, 0 errors)`);
  await context.close();
}

(async () => {
  const args = parseArgs(process.argv);
  const { chromium } = loadPlaywright();
  const executablePath = findBrowserExe();
  const browser = await chromium.launch({ executablePath, headless: true });
  let staticSrv = null;
  try {
    const extraFn = args.extra ? require(path.resolve(args.extra)) : null;
    const jobs = [];
    if (args.site) {
      if (!process.env.SC_PAGES_URL) staticSrv = await startStaticServer(path.resolve(args.site));
      const url = process.env.SC_PAGES_URL || staticSrv.url;
      for (const width of args.viewports) {
        jobs.push([`SITE(${args.site})`, url, false, width]);
      }
    }
    if (args.offline) {
      const url = pathToFileURL(path.resolve(args.offline)).href;
      for (const width of args.viewports) {
        jobs.push([`OFFLINE(${args.offline})`, url, true, width]);
      }
    }
    const primaryIdx = Math.max(0, jobs.findIndex(([, , isOff, w]) => !isOff && w >= 1000));
    await Promise.all(jobs.map(([label, url, isOff, width], idx) =>
      verifyTargetViewport(browser, label, url, isOff, width, args, extraFn, args.full || idx === primaryIdx)
    ));
  } finally {
    if (staticSrv) staticSrv.server.close();
    await browser.close();
  }
})().catch(err => {
  console.error(err);
  process.exitCode = 1;
});
