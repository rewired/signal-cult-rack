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
  await page.goto(targetUrl + '#score-three-lines')
  await page.waitForSelector('#linesPatch')
  await page.locator('#routeChoice button').nth(1).click()
  assert.equal(await page.innerText('#glassName'), 'Pulse +12')
  await page.click('.zoomLesson')
  await page.locator('.scFull img').evaluate(img=>img.decode())
  await page.keyboard.press('Escape')
  const dir = require('node:path').resolve(__dirname, '../../../docs/score')
  for (const [selector, name] of [['#linesPatch','Three Lines.vcv'],['#linesNotes','Glass Steps.score'],['#linesRouter','Three Lines.score']]) {
    const [download] = await Promise.all([page.waitForEvent('download'), page.click(selector)])
    assert.equal(download.suggestedFilename(), name)
    const raw = await fs.readFile(await download.path(), 'utf8')
    const expected = await fs.readFile(dir+'/'+name, 'utf8')
    if(name.endsWith('.vcv')) {
      assert.deepEqual(JSON.parse(raw), JSON.parse(expected))
      assert.ok(/"opacity"\s*:\s*1\.0/.test(raw))
    } else assert.equal(raw, expected)
  }
  await page.goto(targetUrl + '#score-macros')
  await page.waitForSelector('#directV')
  assert.equal(await page.innerText('#directV'),'6.00 V')
  await page.locator('#depthKnob').evaluate(el=>{el.value=-50;el.dispatchEvent(new Event('input'))})
  assert.equal(await page.innerText('#directV'),'2.00 V')
  await page.click('#macroReset')
  assert.equal(await page.innerText('#inverseV'),'4.00 V')
  await page.goto(targetUrl + '#score-nodes')
  await page.fill('#nodeQuery','pitch-cv')
  assert.equal(await page.locator('.scLookup tr:not([hidden]) td strong').count(),1)
  for(const id of ['score-first','score-harmony','score-arrange','score-arp','score-repair']){
    await page.goto(targetUrl+'#'+id)
    await page.waitForSelector('.saveLesson')
    const [download] = await Promise.all([page.waitForEvent('download'),page.click('.saveLesson')])
    assert.equal(await fs.readFile(await download.path(),'utf8'),await page.locator('.scoreCode').first().textContent()+'\n')
  }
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
