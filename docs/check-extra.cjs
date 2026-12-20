// Run via check_manual.cjs --extra docs/check-extra.cjs from the project root.
const fs = require('node:fs')
module.exports = async ({page, assert}) => {
  async function visit(id) {
    await page.evaluate(id => { location.hash = id }, id)
    await page.waitForFunction(id => SCManual.getState().active.id === id, id)
  }
  for (const [id, title, detail] of [
    ['ffmpeg', 'FFmpeg and ffprobe on Windows', 'ffprobe -version'],
    ['mp4', 'From performance to MP4', 'Where your recordings go']
  ]) {
    assert.equal(await page.locator('nav a[href="#'+id+'"]').innerText(), title)
    for (const module of ['Recorder', ...(id==='ffmpeg'?['Media']:[]), 'FormatMaster']) {
      await visit(module)
      assert.ok(!(await page.innerText('article')).includes(detail), module + ' embeds ' + id)
      await page.click('article .quicklinks a[href="#'+id+'"]')
      await page.waitForFunction(id=>SCManual.getState().active.id===id,id)
      assert.equal(await page.innerText('article h1'), title)
      assert.ok((await page.innerText('article')).includes(detail))
      await page.click('article a[href="#'+module+'"]')
      await page.waitForFunction(id=>SCManual.getState().active.id===id,module)
    }
  }
  async function save(button) {
    // Activate the focused control even if a lazy preview changes the layout.
    await button.focus()
    const [download] = await Promise.all([page.waitForEvent('download', {timeout:15000}), button.press('Enter')])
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
      const link = page.locator('a[download="' + file + '"]')
      const url = await link.getAttribute('href')
      const prefix = 'data:application/json;base64,'
      assert.ok(url.startsWith(prefix), id + ' / ' + file)
      assert.ok(Buffer.from(url.slice(prefix.length), 'base64').equals(original), id + ' / ' + file)
      if (id === ids[0]) {
        console.log('Downloading', file, 'from', id)
        assert.ok((await save(link)).equals(original), id + ' / ' + file)
      }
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
  // An image can decode successfully while CSS moves it outside the crop.
  const covered = await page.locator('.cvpic img').evaluate(async img => {
    await img.decode()
    const frame = img.parentElement.getBoundingClientRect()
    const image = img.getBoundingClientRect()
    return frame.width > 0 && frame.height > 0 &&
      image.left <= frame.left && image.right >= frame.right &&
      image.top <= frame.top && image.bottom >= frame.bottom
  })
  assert.ok(covered, 'The Rack screenshot must fill the CV menu crop')
}
