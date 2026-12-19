module.exports = async function patchportExtraChecks({ page, targetUrl, width, assert }) {
  // Verify drum inspector lab
  await page.goto(targetUrl + '#drums');
  await page.waitForSelector('#hits button');
  await page.locator('#hits button').nth(0).click();
  await page.locator('#hits button').nth(2).click();
  assert.equal(((await page.locator('#signals').innerText()).match(/10 V/g) || []).length, 2);

  // Verify CV Base & Influence calculator
  await page.goto(targetUrl + '#mapping');
  await page.waitForSelector('#answer');
  assert.equal(await page.locator('#answer').innerText(), '70%');
  await page.locator('#depth').fill('-20');
  assert.equal(await page.locator('#answer').innerText(), '30%');
  await page.selectOption('#mode', { label: 'Direct CV' });
  assert.equal(await page.locator('#answer').innerText(), '100%');

  // Verify deep-link search to Trigger Notes pin 4 ("Gate Out")
  if (width <= 1050) await page.locator('#menu').click();
  await page.fill('#search', 'Gate Out');
  await page.locator('#results a[href^="#notes/"]').first().click();
  await page.waitForFunction(() => window.SCManual.getState().active?.id === 'notes' && window.SCManual.getState().point === 3);
};
