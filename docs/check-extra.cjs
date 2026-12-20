// Run via check_manual.cjs --extra docs/check-extra.cjs from the project root.
const fs = require('node:fs')
module.exports = async ({page, assert}) => {
  async function visit(id) {
    await page.evaluate(id => { location.hash = id }, id)
    await page.waitForFunction(id => SCManual.getState().active.id === id, id)
  }
  async function save(button) {
    const [download] = await Promise.all([page.waitForEvent('download', {timeout:15000}), button.click()])
    return fs.readFileSync(await download.path())
  }
  for (const [name, ids] of Object.entries({
    'Quarter Turn': ['TileSampler','VideoQuantizer'],
    'Cellular Current': ['FlowField','ReactionDiffusion'],
    'Molten Tide': ['Relief','ReactionDiffusion'],
    'Tidal Memory': ['Islands','TimeField','ReactionDiffusion','Relief'],
    'Tape Loop': ['Splice']
  })) {
    const file = name + '.vcv'
    const original = fs.readFileSync(name === 'Tape Loop' ? 'docs/' + file : file)
    for (const id of ids) {
      await visit(id)
      const bytes = await save(page.locator('a[download="' + file + '"]'))
      assert.ok(bytes.equals(original), id + ' / ' + file)
    }
  }
  await visit('Pattern')
  const example = await save(page.locator('button[onclick="download(current)"]'))
  assert.ok(JSON.parse(example).modules.some(m=>m.plugin==='SignalCultVideo' && m.model==='Pattern'))
  assert.match(example.toString(), /"zoom"\s*:\s*-?\d+\.\d+/)
  await visit('Blend')
  await page.locator('.samples button').first().click()
  await page.locator('article dialog[open]').waitFor()
  await page.keyboard.press('Escape')
  await visit('CrtSim')
  const presets = page.locator('.factory .samples button')
  const name = await presets.first().innerText()
  await page.fill('.factory input[type=search]', name)
  await page.locator('.factory .samples button:visible').first().click()
  const slider = page.locator('article dialog[open] input[type=range]')
  await slider.press('ArrowRight')
  assert.match(await page.locator('article dialog .orig').evaluate(i=>i.style.clipPath), /59%/)
  await page.keyboard.press('Escape')
  await visit('labyrinth')
  await page.click('#labNext')
  await page.click('#labBack')
  await visit('start')
}
