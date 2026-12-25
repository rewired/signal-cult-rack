const fs = require('node:fs/promises')

module.exports = async ({page, targetUrl, width, assert}) => {
  // The preceding search click navigates by hash and clears the search field.
  await page.waitForFunction(() => document.querySelector('#search').value === '')
  if (width <= 1050) await page.click('#menu')
  await page.fill('#search', 'OMN')
  await page.locator('#results a[href="#score-language"]').first().click()
  await page.waitForSelector('.scoreCode')
  const [file] = await Promise.all([page.waitForEvent('download'), page.click('#threeInputs')])
  assert.equal(file.suggestedFilename(), 'Three Inputs.score')
  const original = require('node:path').resolve(__dirname, '../../../docs/score/Three Inputs.score')
  assert.equal(await fs.readFile(await file.path(), 'utf8'), await fs.readFile(original, 'utf8'))
  await page.goto(targetUrl + '#score-play')
  await page.waitForSelector('#keynoteRigs audio')
  assert.equal(await page.locator('#keynoteRigs audio').count(), 4)
  assert.equal(await page.locator('[data-chord]').count(), 8)
  if (width !== 1440) return
  async function checkPatch(selector, name) {
    const [download] = await Promise.all([page.waitForEvent('download'), page.click(selector)])
    assert.equal(download.suggestedFilename(), name + '.vcv')
    const patch = JSON.parse(await fs.readFile(await download.path(), 'utf8'))
    const scores = patch.modules.filter(m => m.plugin === 'SignalCult' && m.model === 'Score')
    assert.ok(scores.length)
    for (const {data} of scores) {
      assert.equal(data.schema, 4)
      assert.ok(!/\(out poly [0-9]/.test(JSON.stringify(data.program)))
    }
  }
  for (const [i, name] of ['Voltage', 'Body', 'Horizon', 'Smoke'].entries()) {
    await checkPatch('[data-patch="' + i + '"]', 'Keynote - ' + name)
  }
  await page.goto(targetUrl + '#score-send')
  await checkPatch('#crossingPatch', 'Crossing')
  await checkPatch('#tidePatch', 'Tide')
}
