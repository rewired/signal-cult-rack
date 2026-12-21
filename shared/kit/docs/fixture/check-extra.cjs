module.exports = async function extraChecks({ page, targetUrl, assert, isOfflineFile }) {
  await page.goto(targetUrl + '#overlay');
  await page.waitForSelector('#fixture-ping');
  assert.ok(await page.evaluate(() => [...document.fonts].some(f => f.family === 'Ox' && f.status === 'loaded')));
  assert.equal(await page.locator('#fixture-ping use').getAttribute('href'), '#sc-repeat');
  assert.ok(await page.evaluate(() => [...document.querySelectorAll('.sc-icon')].every(svg =>
    svg.getAttribute('aria-hidden') === 'true' &&
    document.querySelector(svg.querySelector('use').getAttribute('href')) &&
    (!svg.getClientRects().length || svg.getBBox().width > 0))));
  assert.equal(await page.locator('#sc-lan').count(), 0, 'Unused symbols should stay out of the build');
  assert.match(await page.locator('#credits').evaluate(t => t.content.textContent), /Google Material Symbols Sharp/);
  assert.equal(await page.locator('.manual-cover .product-hero canvas').count(), 1);
  assert.ok(await page.locator('.manual-cover .instrument').isVisible());
  assert.equal(await page.locator('.manual-cover > button').count(), 1);
  assert.ok(await page.locator('.manual-cover > .sc-motion').isVisible());
  // Neither the manual nor the point and rectangle pages opt in.
  assert.equal(await page.evaluate(() => SCManual.getState().config.outsideMarkers), true);
  assert.equal(await page.locator('article .figure.outside').count(), 1);
  await page.click('#fixture-ping');
  assert.equal(await page.locator('#fixture-out').innerText(), 'pong:{"x":15.0,"zoom":1.0}');

  assert.equal(await page.textContent('#prepared'), isOfflineFile ? 'offline' : 'site');
  const [file] = await Promise.all([
    page.waitForEvent('download'), page.click('article .hotspot')
  ]);
  assert.equal(file.suggestedFilename(), 'Fixture.vcv');
  assert.match(require('fs').readFileSync(await file.path(), 'utf8'), /"x": 7\.0,/);
  if (!await page.locator('#search').isVisible()) await page.click('#menu');
  await page.fill('#search', 'test oscillator');
  await page.click('#results a');
  await page.waitForFunction(() => document.body.dataset.path === 'model/7');

  await page.evaluate(() => {
    const src = document.querySelector('article .figure img').src;
    SCManual.openGallery({src, original: src, caption: 'A < B & C'});
  });
  assert.equal(await page.innerText('.sc-gallery b'), 'A < B & C');
  await page.press('.sc-gallery input', 'ArrowRight');
  assert.match(await page.locator('.sc-gallery .orig').evaluate(i => i.style.clipPath), /59%/);
  await page.click('.sc-gallery button');
  await page.waitForSelector('.sc-gallery', {state:'detached'});

  // A successfully decoded image can still be completely outside its frame.
  const checkContent = require('../check_content.cjs');
  await page.evaluate(() => {
    const box = document.createElement('div');
    box.id = 'bad-crop';
    box.style.cssText = 'position:relative;overflow:hidden;width:80px;height:60px';
    const img = document.querySelector('article .figure img').cloneNode();
    img.style.cssText = 'position:absolute;left:-116%;width:422%;max-width:100%';
    img.alt = 'Clipped example';
    box.append(img);
    document.querySelector('article').append(box);
  });
  const result = await page.evaluate(checkContent);
  assert.ok(result.problems.includes('Empty or clipped media: Clipped example'));
  await page.evaluate(() => document.querySelector('#bad-crop').remove());

  // Reproduce the Melody Lab regression without loading any plugin-specific CSS.
  const checkLayout = require('../check_layout.cjs');
  await page.evaluate(() => {
    document.querySelector('article').insertAdjacentHTML('beforeend', `
      <section id="layout-probe" style="font:16px monospace">
        <div class="num" id="track-info">2 tracks · 16 steps · ×2</div>
        <a id="form-link" style="display:block;overflow-wrap:anywhere">FORM ↗</a>
        <div id="cut" style="white-space:nowrap;overflow:hidden">Scene</div>
        <label id="voice" style="display:block">Reply<select><option>Echo</option></select></label>
        <div style="width:60px">Two short words</div>
      </section>`);
  });
  assert.deepEqual(await page.evaluate(checkLayout), []);
  await page.evaluate(() => {
    for (const id of ['form-link','track-info','cut']) {
      document.getElementById(id).style.width='24px';
    }
    document.getElementById('track-info').style.overflowWrap='anywhere';
    document.querySelector('#voice select').style.marginLeft='-30px';
  });
  const defects = await page.evaluate(checkLayout);
  assert.ok(defects.some(s => s.startsWith('Split word FORM ')), defects.join('\n'));
  assert.ok(defects.some(s => s.includes('#track-info')), defects.join('\n'));
  assert.ok(defects.some(s => s.startsWith('Clipped content #cut')), defects.join('\n'));
  assert.ok(defects.some(s => s.startsWith('Control overlap')), defects.join('\n'));
  await page.evaluate(() => document.getElementById('layout-probe').remove());

  // Verify bilingual toggle on #rect
  await page.goto(targetUrl + '#rect');
  await page.waitForSelector('[data-action="lang"][data-lang="de"]');
  assert.equal(await page.locator('article .figure.outside').count(), 1);
  assert.equal(await page.getAttribute('body', 'data-path'), null);
  await page.click('[data-action="lang"][data-lang="de"]');
  assert.match(await page.locator('article h2').innerText(), /Deutsche Anleitung/);
  // A deliberate exception stays local to the page.
  await page.evaluate(() => {
    SCManual.getState().active.outsideMarkers = false;
    SCManual.go();
  });
  assert.ok(await page.locator('article .hot .pin').count());
  assert.equal(await page.locator('article .figure.outside').count(), 0);
};
