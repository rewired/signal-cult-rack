// Run via check_manual.cjs --extra docs/check-extra.cjs from the project root.
const fs = require('node:fs')
module.exports = async ({page, assert, isOfflineFile}) => {
  async function visit(id) {
    await page.evaluate(id => { location.hash = id }, id)
    await page.waitForFunction(id => SCManual.getState().active.id === id, id)
  }
  await visit('analog-video')
  await page.waitForSelector('#analog-rate')
  await page.selectOption('#analog-rate','96000')
  assert((await page.textContent('#analog-clock')).includes('74.07 scans/s'), 'Analog scan clock')
  await page.waitForFunction(()=>['Two VCV Scopes','Rack comparison'].every(prefix=>
    Array.from(document.querySelectorAll('#content img')).some(i=>i.alt.startsWith(prefix) && i.naturalWidth>1000)))
  for (const [oldId,id] of [['VideoToSignal','LumaProbe'],['SignalToVideo','LumaDrive'],['ShaderCult','ShaderRite'],['ShaderCultCV','ShaderRiteCV']]) {
    await page.evaluate(key => { location.hash = key+'/1' }, oldId)
    await page.waitForFunction(key => SCManual.getState().active.id === key, id)
    assert.equal(await page.evaluate(() => location.hash), '#'+id+'/1')
  }
  for (const [id, expected] of [
    ['Pattern',['480 × 270','24 fps']],
    ['TimeField',['1920 × 1080','24 fps']],
    ['SdfBoolean',['Follows the input']],
    ...['VectorShape','VectorText','TextCue','VectorSvg','VectorArray','VectorTransform',
        'VectorSelect','VectorStyle','VectorRender','Ascend'].map(id=>[id,['−10 to +10 V','Half the picture height']]),
    ['VectorMerge',['Half the picture height']]
  ]) {
    await visit(id)
    const row = page.locator('article dl.sc-settings')
    assert.deepEqual(await row.locator('dd').allTextContents(),expected,id)
    assert.ok(await row.evaluate(el=>el.scrollWidth <= el.clientWidth + 1),id)
  }
  await visit('start')
  assert.match(await page.innerText('article'), /Apple Software Renderer/)
  const nav = await page.locator('nav a').evaluateAll(links => links.map(link => link.getAttribute('href')))
  const groups = page.locator('article .module-index details')
  assert.equal(await groups.locator('img').count(), 0, 'Previews must wait for the first expansion')
  for (const group of await groups.all()) {
    await group.locator('summary').click()
    await group.locator('a.card').first().waitFor()
    assert.equal(await page.locator('.module-index details:not([open]) img').count(), 0)
  }
  const modules = require('../plugin.json').modules.map(m => '#' + m.slug)
  const cards = await page.locator('article .module-index a.card').evaluateAll(links =>
    links.map(link => link.getAttribute('href')))
  assert.deepEqual(cards, nav.filter(href => modules.includes(href)), 'Module cards must follow chapter order')
  assert.deepEqual([...cards].sort(), modules.sort(), 'Expected one card per Video module')
  for (const [main, expander] of [['VectorText', 'TextCue'], ['Mesh', 'MeshCV'], ['ShaderRite', 'ShaderRiteCV']]) {
    const index = nav.indexOf('#' + main)
    assert.ok(index >= 0, `Missing chapter for ${main}`)
    assert.equal(nav[index + 1], '#' + expander, `${expander} must follow ${main}`)
  }
  for (const id of ['VectorSvg', 'VectorMerge', 'VectorSelect', 'VectorStyle', 'TextCue', 'MeshCV', 'ShaderRite', 'ShaderRiteCV', 'ShaderRiteAudio']) {
    assert.ok(await page.locator(`article a[href="#${id}"]`).count(), `Missing quick-start link to ${id}`)
    await visit(id)
    assert.ok(await page.locator('article .figure img').count(), `Missing panel tour for ${id}`)
    await visit('start')
  }
  for (const [id, words] of [
    ['ShaderRiteAudio', ['Telemetry', 'iHistory', 'iSpectrum', 'iRMS']],
    ['ShaderRite', ['Ctrl+Enter', 'Raymarching Monolith', 'Four Echoes', 'Common', 'iBufferD', 'iBufferA', 'mainSound', 'hot-reload']],
    ['Mesh', ['Ping-Pong', 'Clip crossfade', 'SC_DISPLAY_01', 'Part / Material ID']],
    ['Ascend', ['16 pitch and gate pairs', 'Ribbon', 'Trace', 'Vector Render', 'Embers', 'Crystal', 'Radial']],
    ['VectorShape', ['Rounded Rectangle', 'Sides', 'Detail']],
    ['VectorRender', ['VIDEO', 'MASK', 'ID', 'DIST', 'signed distance field']],
    ['TextCue', ['LRC', 'SRT', 'Trigger', 'PROG']]
  ]) {
    await visit(id)
    const article = await page.innerText('article')
    for (const word of words) assert.ok(article.includes(word), `${id} is missing ${word}`)
  }
  for (const id of ['VideoSend', 'VideoReceive']) {
    await visit(id)
    await page.click(".sc-topics [data-help=sharing]")
    const sharing = await page.innerText('article')
    for (const protocol of ['Spout', 'Syphon', 'PipeWire', 'DMA-BUF', 'SHM']) assert.ok(sharing.includes(protocol))
    assert.doesNotMatch(sharing, /Spout requires Windows/)
    assert.match(sharing, /Syphon off/)
    assert.match(sharing, /Open manual/)
    for (const target of ['/releases/latest', '#build']) {
      assert(await page.locator('article a[href="https://github.com/rewired/signal-cult-rack' + target + '"]').count())
    }
    await page.keyboard.press('Escape')
  }
  // Similar names refer to different Rack selectors. Only canvas presets offer Free.
  for (const [module, field, choices] of [
    ['FormatMaster', 'OFFLINE RESOLUTION', '1080p · 4K UHD'],
    ['TimeField', 'HISTORY RESOLUTION', 'Full · Half · Quarter'],
    ['FastBlur', 'WORKING RESOLUTION', 'Quarter · Half · Full'],
    ['Fractal', 'INTERNAL RESOLUTION', 'Ultra · 100%'],
    ['DistanceField3D', 'INTERNAL RESOLUTION', 'Ultra · 100%'],
    ['Pattern', 'RESOLUTION PRESET', 'Free (1–4096 px per side)'],
    ['LumaDrive', 'LEVEL RESOLUTION', 'Free (1–4096 px per side)']
  ]) {
    await visit(module)
    const summary = page.locator('article .ref .entry button').filter({hasText: field}).locator('small')
    assert.ok((await summary.textContent()).includes(choices), module+' '+field)
  }
  // Text fills the Format Master controls. Keep the numbers outside the
  // image, including in the enlarged view, and the focus outline inside it.
  await visit('FormatMaster')
  for (const root of ['article','dialog']) {
    if(root==='dialog') await page.click('article [data-action="zoom"]')
    const panel=page.locator(root+' .rail-wrap')
    await panel.locator('img').evaluate(img=>img.decode())
    assert.equal(await panel.locator('.pin').count(),12)
    assert.ok(await panel.evaluate(el=>{
      const img=el.querySelector('img').getBoundingClientRect()
      const pins=Array.from(el.querySelectorAll('.pin'),p=>p.getBoundingClientRect())
      return pins.every((a,i)=>(a.right<=img.left || a.left>=img.right) &&
        pins.slice(i+1).every(b=>a.bottom<=b.top || b.bottom<=a.top || a.left>=b.right || b.left>=a.right))
    }),root+' Format Master markers cover text or overlap')
    await panel.locator('[data-index="11"]').click()
    assert.ok(await panel.evaluate(el=>{
      const img=el.querySelector('img').getBoundingClientRect()
      const frame=el.querySelector('.format-field').getBoundingClientRect()
      return frame.left>=img.left && frame.right<=img.right &&
        Math.abs((frame.top-img.top)/img.height-254/380)<0.005 && frame.width>img.width*0.9
    }),root+' Active master highlight misses the status row')
    if(root==='dialog') await page.click('#dismiss')
  }
  await page.click('article [data-action="pins"]')
  assert.equal(await page.locator('article .format-field').isVisible(),false)
  await page.click('article [data-action="pins"]')
  // The unpatched panel decodes too. Check the actual moving picture and
  // both vector faces for every format, including the fallback if autoplay fails.
  await visit('Plate')
  const sources = new Set()
  const loop = page.locator('article .plate-loop')
  for (const [mode,ratio] of [['wide',16/9],['classic',4/3],['square',1],['tall',3/4],['portrait',9/16],['label',0]]) {
    await page.click('[data-variant="'+mode+'"]')
    for (const theme of ['light','dark']) {
      await page.click('[data-action="'+theme+'"]')
      const img = page.locator('article .figure img')
      await img.evaluate(el=>el.decode())
      sources.add(await img.getAttribute('src'))
      if (!ratio || page.url().startsWith('file:') && !isOfflineFile) continue
      const contrast = await page.locator('article .plate-still').evaluate(async still=>{
        const el=new Image()
        el.src=still.style.backgroundImage.slice(5,-2)
        await el.decode()
        const ctx=document.createElement('canvas').getContext('2d')
        ctx.drawImage(el,20,110,200,80,0,0,200,80)
        const green=ctx.getImageData(0,0,200,80).data.filter((_,i)=>i%4===1)
        return Math.max(...green)-Math.min(...green)
      })
      assert.ok(contrast>100, 'Missing Pattern preview in '+mode+' '+theme)
    }
    if (!ratio) {
      assert.equal(await loop.count(),0)
      assert.equal(await page.locator('article .plate-still').count(),0)
      assert.ok(await page.locator('#plate-play').isHidden())
      continue
    }
    if (await page.innerText('#plate-play')==='Play preview') await page.click('#plate-play')
    await page.waitForFunction(()=>document.querySelector('article .plate-loop')?.currentTime>0.05)
    assert.ok(await loop.isVisible())
    const size = await loop.boundingBox()
    assert.ok(Math.abs(size.width/size.height-ratio)<0.02, mode)
    assert.equal(await loop.evaluate(el=>el.videoWidth),208)
  }
  assert.equal(sources.size,12,'Expected six distinct Plate panels per theme')
  await page.click('[data-variant=portrait]')
  await page.click('#plate-play')
  assert.ok(await loop.evaluate(el=>el.paused))
  await page.click('#plate-play')
  await page.click('[data-action=zoom]')
  await page.waitForSelector('dialog .plate-loop')
  await page.click('#dismiss')

  for (const [id, title, detail] of [
    ['ffmpeg', 'FFmpeg and ffprobe', 'ffprobe -version'],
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
    'Scenes - Track to Picture': ['Scenes'],
    'Scenes - Picture to Track': ['Scenes'],
    'Scenes - Blend Plus': ['Scenes'],
    'Quarter Turn': ['TileSampler','VideoQuantizer'],
    'Cellular Current': ['FlowField','ReactionDiffusion'],
    'Molten Tide': ['Relief','ReactionDiffusion'],
    'Tidal Memory': ['Islands','TimeField','ReactionDiffusion','Relief'],
    'Tape Loop': ['Splice']
  })) {
    const file = name + '.vcv'
    const folder = name.startsWith('Scenes - ') ? '../docs/scenes/' : name === 'Tape Loop' ? 'docs/' : ''
    const original = fs.readFileSync(folder + file)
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
  // Verify the visible guides in both builds, including multiple grids on one page.
  for (const [id, counts] of Object.entries({
    VectorShape:[10], Pattern:[3], Noise:[21], DistanceField:[37,2,8],
    Blend:[11], BlendPlus:[11], SdfBoolean:[2,8], Fractal:[10,4],
    DistanceField3D:[15,2,7,4], CrtSim:[26]
  })) {
    await visit(id)
    assert.deepEqual(await page.locator('.sc-guide .sc-grid').evaluateAll(grids =>
      grids.map(grid => grid.querySelectorAll('.sc-card').length)), counts, id)
    await page.locator('.sc-guide .sc-grid img').evaluateAll(images => Promise.all(images.map(img => {
      img.loading = 'eager'
      return img.decode()
    })))
    if (id === 'DistanceField' || id === 'SdfBoolean') {
      assert.deepEqual(await page.locator('.sc-guide .sc-pair b').allTextContents(),['A · Circle','B · Square'])
      assert.equal(await page.locator('.sc-guide .sc-grid').last().locator('small').count(),8)
    }
    await page.locator('.sc-guide-links button').first().click()
    assert.ok(await page.locator('.sc-guide').first().evaluate(el => el === document.activeElement), id)
    if (id === 'DistanceField' || id === 'Noise') {
      const first = page.locator('.sc-guide img').first()
      const src = await first.getAttribute('src')
      for (const button of (await page.locator('.outputs button').all()).slice(1)) {
        await button.click()
        assert.ok(src !== await first.getAttribute('src'))
        await page.locator('.sc-guide .sc-grid').first().locator('img').evaluateAll(images => Promise.all(images.map(img => img.decode())))
        await first.locator('..').press('Enter')
        const preview = page.locator('dialog.sc-gallery[open]')
        assert.ok((await preview.getAttribute('aria-label')).endsWith(await button.innerText()))
        assert.ok(await preview.locator('img').evaluate(img=>img.src) === await first.evaluate(img=>img.src))
        await page.keyboard.press('Escape')
        await preview.waitFor({state:'detached'})
      }
    }
    if (id === 'Fractal' || id === 'DistanceField3D') {
      await page.getByRole('button', {name:'Camera paths', exact:true}).click()
      assert.equal(await page.evaluate(() => document.activeElement.textContent), 'Camera paths')
      await page.click('.sc-topics [data-help=camera]')
      assert.equal(await page.locator('.sc-help .sc-pair').last().locator('button').count(), 10)
      await page.keyboard.press('Escape')
    }
  }
  for (const [module, topic] of [['Islands','tidal'],['Relief','molten'],['FlowField','cellular'],['TileSampler','quarter']]) {
    await page.evaluate(hash => { location.hash = hash }, module + '/' + topic)
    const lesson = page.locator('dialog.sc-help[open]')
    await lesson.waitFor()
    assert.match(await lesson.innerText(), /Shift/)
    assert.equal(await lesson.locator('details').count() > 0, true)
    const demo = lesson.locator('.sc-example')
    const note = demo.locator('.sc-ex-note')
    const original = await note.innerText()
    const choose = value => demo.locator('[data-choice="' + value + '"]').click()
    const picture = () => demo.locator('canvas').evaluate(el => el.toDataURL())
    const before = topic === 'molten' ? null : await picture()
    if (topic === 'quarter') {
      await choose(8)
      assert.match(await note.innerText(), /45° per step/)
      await demo.locator('[name=scale]').press('Home')
      assert.match(await note.innerText(), /100%/)
    } else if (topic === 'tidal') {
      await choose(4)
      assert.match(await note.innerText(), /19 frames back/)
      await demo.locator('[name=depth]').press('Home')
      assert.match(await note.innerText(), /0 frames back/)
    } else if (topic === 'molten') {
      const images = () => demo.locator('img').evaluateAll(img => img[0].src === img[1].src)
      assert.equal(await images(), false)
      await demo.locator('.sc-compare input').press('End')
      assert.equal(await demo.locator('.sc-compare i').evaluate(el => el.style.left), '100%')
      await choose(0)
      assert.equal(await images(), true)
    } else {
      for (const stage of ['Bloom','Trace','Shoal']) {
        await demo.getByRole('button',{name:'Next',exact:true}).click()
        assert.ok((await note.innerText()).startsWith(stage))
      }
      const eight = await picture()
      await choose(4)
      assert.match(await note.innerText(), /90°/)
      assert.ok(eight !== await picture())
    }
    if (before) assert.ok(before !== await picture())
    assert.ok(await demo.evaluate(el => el.scrollWidth <= el.clientWidth + 1))
    await demo.getByRole('button',{name:'Reset example'}).click()
    assert.equal(await note.innerText(), original)
    if (before) assert.ok(before === await picture())
    await page.keyboard.press('Escape')
    await lesson.waitFor({state:'detached'})
  }
  await visit('Pattern')
  const example = await save(page.locator('button[onclick="download(current)"]'))
  assert.ok(JSON.parse(example).modules.some(m=>m.plugin==='SignalCult' && m.model==='Pattern'))
  assert.match(example.toString(), /"zoom"\s*:\s*-?\d+\.\d+/)
  await visit('Blend')
  await page.locator('.samples button').first().click()
  await page.locator('article dialog[open]').waitFor()
  await page.keyboard.press('Escape')
  await visit('CrtSim')
  await page.click('.sc-topics [data-help=signature]')
  const results = page.locator('.sc-help .sc-card')
  assert.equal(await results.count(), 5)
  await results.first().click()
  assert.ok((await page.locator('dialog.sc-gallery p').innerText()).includes(await results.first().locator('small').innerText()))
  await page.locator('dialog.sc-gallery input[type=range]').press('ArrowRight')
  assert.match(await page.locator('dialog.sc-gallery .orig').evaluate(i=>i.style.clipPath), /59%/)
  await page.keyboard.press('Escape')
  await page.locator('dialog.sc-gallery').waitFor({state:'detached'})
  await page.keyboard.press('Escape')
  await page.locator('dialog.sc-help').waitFor({state:'detached'})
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
  await visit('Media')
  const clip = await save(page.locator('a[download="Signal Cult - Mushroom.webm"]'))
  assert.equal(clip.readUInt32BE(0), 0x1a45dfa3, 'Expected a WebM container')
  await visit('start')
}
