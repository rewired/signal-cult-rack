module.exports = async function extraChecks({ page, targetUrl, assert }) {
  await page.goto(targetUrl + '#overlay');
  await page.waitForSelector('#fixture-ping');
  await page.click('#fixture-ping');
  assert.equal(await page.locator('#fixture-out').innerText(), 'pong:{"x":15.0,"zoom":1.0}');

  // Verify bilingual toggle on #rect
  await page.goto(targetUrl + '#rect');
  await page.waitForSelector('[data-action="lang"][data-lang="de"]');
  await page.click('[data-action="lang"][data-lang="de"]');
  assert.match(await page.locator('article h2').innerText(), /Deutsche Anleitung/);
};
