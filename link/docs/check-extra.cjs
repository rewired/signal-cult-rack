module.exports = async function linkExtraChecks({ page, targetUrl, assert }) {
  await page.goto(targetUrl + '#start-de');
  await page.waitForFunction(() => window.SCManual.getState().active?.id === 'start' && window.SCManual.getState().lang === 'de');
  assert.match(await page.locator('article').innerText(), /keinen Keygen/);
  for (const lang of ['de', 'en']) {
    if (lang === 'en') await page.click('[data-action="lang"][data-lang="en"]');
    assert.match(await page.locator('article').innerText(), /Copy session key.*Paste session key/s);
    await page.click('article [data-help=counters]');
    const dialog = page.locator('dialog.sc-help[open]');
    assert.equal((await dialog.locator('h2').innerText()).trim(), lang === 'de' ? 'LINK und RX' : 'LINK and RX');
    assert.match(await dialog.innerText(), /LINK 1.*RX 0/s);
    const example = dialog.locator('.sc-ex-flow');
    assert.match(await example.innerText(), lang === 'de' ? /Signalempfang/ : /Incoming channels/);
    await example.locator('.sc-ex-choices').first().locator('[data-choice=true]').click();
    assert.match(await example.innerText(), /LINK 1.*RX 1/s);
    await page.keyboard.press('Escape');
    await dialog.waitFor({state:'detached'});
    await page.waitForFunction(() => {
      const steps = [...document.querySelectorAll('[data-link-zone]')];
      return steps.length === 5 && steps.every(box => {
        const bounds = box.getBoundingClientRect();
        const mark = box.querySelector('span').getBoundingClientRect();
        return box.querySelector('img').naturalWidth && mark.width > 0 && mark.height > 0 &&
          mark.left >= bounds.left && mark.right <= bounds.right &&
          mark.top >= bounds.top && mark.bottom <= bounds.bottom;
      });
    });
  }

  for (const [hash, lang] of [['internet', 'en'], ['internet-de', 'de']]) {
    await page.goto(targetUrl + '#' + hash);
    await page.waitForFunction(lang => window.SCManual.getState().active?.id === 'internet' &&
      window.SCManual.getState().lang === lang, lang);
    const text = await page.locator('article').innerText();
    assert.match(text, /WebRTC.*TURN.*Direct TCP/s);
    assert.match(text, /TCP 53550/);
    assert.match(text, /UDP 53549/);
    assert.match(text, lang === 'de' ? /Host-Token bleibt beim Host/ : /Never ask for the host token/);
  }

  // Check legacy #lan-de deep-link switches to German
  await page.goto(targetUrl + '#lan-de');
  await page.waitForFunction(() => window.SCManual.getState().active?.id === 'lan' && window.SCManual.getState().lang === 'de');
  assert.match(await page.locator('article').innerText(), /Verbindung herstellen/);

  await page.click('article details:has(a[href="#poly-de"]) > summary');
  await page.click('article a[href="#poly-de"]');
  await page.waitForFunction(() => window.SCManual.getState().active?.id === 'poly' && window.SCManual.getState().lang === 'de');

  // Switch back to EN on #poly
  await page.locator('[data-action="lang"][data-lang="en"]').click();
  assert.match(await page.locator('article').innerText(), /Build a modulation cable/);
};
