// Run after panel_preview.py. Pass the path of its standalone HTML as the first argument.
const assert = require('node:assert/strict')
const path = require('node:path')
const {pathToFileURL} = require('node:url')
const fs = require('node:fs')
const {chromium} = require('playwright-core')

async function check(page, width, theme) {
  const panel = page.locator('#filter-panel')
  const result = await page.evaluate(() => {
    const svg = document.querySelector('#filter-panel svg')
    const slots = svg.querySelectorAll('[data-param]')
    const errors = []
    for (let i=0; i<names.length; ++i) {
      choose(i)
      const labels = svg.querySelectorAll('text[opacity]')
      if (labels.length<14 || labels.length>16) errors.push([i,'label count'])
      for (const label of labels) {
        const r = label.getBBox()
        if (!r.width || r.width>46 || r.x<0 || r.x+r.width>450 || r.y+r.height>380)
          errors.push([i,label.textContent,r.width])
        // Keep the text clear of the CV plug and the outer ring in each row.
        if (r.y<305 && (r.x<38 || r.x+r.width>88))
          errors.push([i,'CV clearance',label.textContent,r.x,r.width])
      }
      if (!svg.textContent.includes(names[i]) || +slots[0].getAttribute('aria-valuenow')!==i)
        errors.push([i,'type'])
    }
    choose(50)
    return [names.length, slots.length, svg.querySelectorAll('[data-port]').length,
      svg.querySelectorAll('image,foreignObject').length, errors, document.documentElement.scrollWidth]
  })
  assert.deepEqual(result,[81,7,13,0,[],width])
  assert.match(await panel.textContent(), /LP\/N\/HP/)
  const type = panel.locator('[data-param="0"]')
  await type.press('ArrowRight')
  assert.equal(await type.getAttribute('aria-valuenow'),'51')
  await type.press('Home')
  assert.equal(await type.getAttribute('aria-valuenow'),'7')
  await page.selectOption('#models','58')
  assert.match(await panel.textContent(), /Vowel X/)
  const [save] = await Promise.all([page.waitForEvent('download'),page.click('#save')])
  const file=path.join(path.dirname(process.argv[2]),'FilterCult-'+theme+'.svg')
  await save.saveAs(file)
  const xml = fs.readFileSync(file,'utf8')
  assert.doesNotMatch(xml, /<image\b|<script\b|data:image|<foreignObject|var\(--/i)
  assert.match(xml,/SIL Open Font License/)
  const checkSvg=await page.context().newPage()
  try {
    await checkSvg.goto(pathToFileURL(file).href)
    assert.equal(await checkSvg.locator('parsererror').count(),0)
    assert.equal(await checkSvg.locator('[data-port]').count(),13)
    assert.equal(await checkSvg.locator('svg').first().evaluate(svg=>
      [...svg.querySelectorAll('use')].every(u=>u.getBBox().width>0)),true)
  } finally { await checkSvg.close() }
  console.log('PASS',width,theme,'81 types, geometry, keyboard, offline SVG export')
}

;(async()=>{
  const browser=await chromium.launch({executablePath:process.env.BROWSER_EXE, args:['--disable-gpu']})
  try {
    const context=await browser.newContext()
    const page=await context.newPage()
    const errors=[]
    page.on('pageerror',err=>errors.push(err.message))
    await page.context().setOffline(true)
    await page.goto(pathToFileURL(path.resolve(process.argv[2])).href)
    await page.evaluate(()=>document.fonts.ready)
    for (const width of [1440,390]) {
      await page.setViewportSize({width,height:960})
      for (const theme of ['dark','light']) {
        await check(page,width,theme)
        await page.click('#panel-theme')
      }
    }
    assert.deepEqual(errors,[])
  } finally { await browser.close() }
})().catch(err=>{console.error(err);process.exitCode=1})
