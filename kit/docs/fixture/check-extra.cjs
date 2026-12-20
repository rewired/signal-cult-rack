module.exports = async function extraChecks({ page, targetUrl, assert, isOfflineFile }) {
  await page.goto(targetUrl + '#overlay');
  await page.waitForSelector('#fixture-ping');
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

  // Verify bilingual toggle on #rect
  await page.goto(targetUrl + '#rect');
  await page.waitForSelector('[data-action="lang"][data-lang="de"]');
  assert.equal(await page.getAttribute('body', 'data-path'), null);
  await page.click('[data-action="lang"][data-lang="de"]');
  assert.match(await page.locator('article h2').innerText(), /Deutsche Anleitung/);
};
