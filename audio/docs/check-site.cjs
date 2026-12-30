// Exercise the Pages build at its project subpath with no external requests.
const { chromium } = (() => {
 try { return require('playwright') }
 catch (err) {
  if (err.code !== 'MODULE_NOT_FOUND') throw err
  return require('playwright-core')
 }
})()
const assert = require('node:assert/strict')
const path = require('node:path')
const fs = require('node:fs')
const registry = require('../../shared/kit/docs/products.json')
const root = path.resolve('_site')
const base = process.env.SC_PAGES_URL || registry.products.audio.siteUrl
;(async () => {
 const browser = await chromium.launch({executablePath:process.env.BROWSER_EXE})
 try {
  const page = await browser.newPage()
  const errors = []
  page.on('pageerror', e => errors.push(e.message))
  page.setDefaultTimeout(5000)
  page.setDefaultNavigationTimeout(30000)
  await page.route('**/*', route => {
   const url = route.request().url()
   if (!url.startsWith(base)) {
    errors.push(url)
    return route.abort()
   }
   if (process.env.SC_PAGES_URL) return route.continue()
   const name = decodeURIComponent(url.slice(base.length).split('?')[0])
   const file = path.resolve(root, !name || name.endsWith('/') ? name+'index.html' : name)
   if (!file.startsWith(root+path.sep) || !fs.existsSync(file)) {
    errors.push(name)
    return route.abort()
   }
   return route.fulfill({path:file})
  })
  for (const width of [1440,390]) {
   await page.setViewportSize({width,height:960})
   await page.goto(base)
   await page.evaluate(async () => {
    await document.fonts.ready
    await Promise.all([...document.images].map(img=>img.decode()))
   })
   assert.equal(await page.locator('.manual-cover h1').textContent(), 'AUDIO')
   assert(await page.locator('.product-hero canvas').isVisible())
   await page.click('.entry-actions button')
   assert(await page.locator('.audio-intro').evaluate(el => el === document.activeElement))
   assert.equal(page.url(), base)
   const modules = require('../../plugin.json').modules.filter(m=>m.manualUrl?.startsWith(registry.products.audio.siteUrl))
   const cards = page.locator('.group article')
   assert.deepEqual((await cards.locator('h3').allTextContents()).sort(),modules.map(m=>m.name).sort())
   assert.equal(await cards.last().getAttribute('id'),'plate')
   for (const module of modules) {
    const card = cards.filter({has:page.getByRole('heading',{name:module.name,exact:true})})
    const href = module.manualUrl.slice(registry.products.audio.siteUrl.length)
    if (href !== '#plate') {
     assert.equal(await card.locator('a.panel').getAttribute('href'),href)
     assert.equal(await card.locator('.links a').first().getAttribute('href'),href)
    }
    assert(await card.evaluate(el=>{
     const frame=el.querySelector('.panel').getBoundingClientRect()
     const hp=parseInt(el.querySelector('small').textContent)
     return [...el.querySelectorAll('.panel img')].every(img=>{
      const box=img.getBoundingClientRect()
      return box.height>0 && Math.abs(box.width-box.height*hp*15/380)<1 &&
       box.left>=frame.left && box.right<=frame.right && box.top>=frame.top && box.bottom<=frame.bottom
     })
    }), 'Panel bounds or proportions for '+module.name+' at '+width)
   }
   assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth))
   assert.equal(await page.locator('nav a').last().getAttribute('href'), (process.env.SC_PAGES_HOME || registry.homeUrl) + '#combined')
   await page.screenshot({path:'build/home-'+width+'.png',fullPage:true})
   await page.goto(base+'plate/#tour')
   await page.waitForURL(base+'#plate')
   assert.match(await page.locator('#plate').innerText(),/Plate 4P/)
   await page.goto(base)
   await page.click('.links a[href="drift/#start"]')
   await page.waitForURL(base+'drift/#start')
   for (const url of [base+'drift/#start',base+'drift/']) {
    await page.goto(url)
    assert.equal(await page.innerText('#content > h1'),'Turn a few notes into a changing melody.')
    assert(await page.locator('#content .setup').isVisible())
    assert.equal(await page.locator('.manual-cover, .tour').count(),0)
   }
   await page.click('.begin a[href="#all"]')
   await page.waitForSelector('article .hot')
   await page.goto(base)
   await page.click('.links a[href="filtercult/#intro"]')
   await page.waitForURL(base+'filtercult/#intro')
   for (const url of [base+'filtercult/#intro',base+'filtercult/']) {
    await page.goto(url)
    assert.equal(await page.innerText('#content > h1'),'Hear how 81 filters change the same sound.')
    assert(await page.locator('#content .setup').isVisible())
    assert.equal(await page.locator('.manual-cover, .tour').count(),0)
    assert.deepEqual(await page.locator('.begin a').evaluateAll(nodes=>nodes.map(a=>a.hash)),['#tour','#lab','#start'])
   }
   await page.click('.begin a[href="#tour"]')
   await page.waitForSelector('article .hot')
   assert.equal(await page.locator('.manual-cover, #content .setup, #content .begin').count(),0)
   await page.goto(base)
   for (const {manualUrl} of modules) {
    const href = manualUrl.slice(registry.products.audio.siteUrl.length)
    if (href === '#plate') continue
    const [module,chapter] = href.split('/#')
    await page.click('.panel[href="'+module+'/#'+chapter+'"]')
    await page.waitForURL(base+module+'/#'+chapter)
    await page.waitForSelector('article .hot')
    if (module === 'drift') {
     for (const id of ['all','edit','all']) {
      await page.goto(base+'drift/#'+id)
      await page.waitForSelector('nav a[aria-current][href="#'+id+'"]', {state:"attached"})
      assert.equal(await page.locator('.manual-cover, #content .setup, #content .begin').count(),0)
      assert.equal(await page.innerText('#content > h1'),id==='all'?'Tracks & melodies':'Draw notes')
      assert(await page.locator('#content > h1 .product-mark').isVisible())
     }
    }
    await page.click('header a[href="../"]')
    await page.waitForURL(base)
   }
  }
  for(const width of [390,1440]){
   await page.setViewportSize({width,height:960})
   await page.goto(base+'drift/#all/5')
   await page.waitForSelector('.guide h2')
   assert.equal(await page.innerText('.guide h2'),'Direction')
   const roll=page.locator('article .item').filter({hasText:'ROLL'})
   await roll.click()
   assert.equal(await page.innerText('.guide h2'),'ROLL')
   assert.match(await page.innerText('.guide'),/selected track/)
   const rollText=await page.locator('.guide').evaluate(el =>
    ['h2','.exercise-value','p','.tip'].map(selector=>el.querySelector(selector).textContent.trim()))
   const hash=new URL(page.url()).hash
   assert.equal(hash,'#all/92')
   await page.goto(base+'drift/#ref')
   const entry=page.locator('details.entry').filter({has:page.locator('a[href="#all/92"]')})
   assert.equal(await entry.locator('summary').textContent(),rollText[0]+rollText[1])
   assert.equal(await entry.locator('p').textContent(),rollText.slice(2).join(' '))
   await entry.locator('summary').click()
   await entry.locator('a').click()
   await page.waitForSelector('article .hot.active[title="ROLL"]')
   await page.click('article .hotspot[data-value="18"]')
   assert.equal(await page.innerText('.guide h2'),'ALL')
   await page.goto(base+'drift/'+hash)
   await page.waitForSelector('article .hot.active[title="ROLL"]')
   await page.waitForFunction(()=>{
    const target=document.querySelector('article .hot.active').getBoundingClientRect()
    const plate=document.querySelector('article .plate').getBoundingClientRect()
    return target.left>=plate.left && target.right<=plate.right && target.top>=0 && target.bottom<=innerHeight
   })
  }
  // Drift rounds the signed CV delta before adding it, including negative ties.
  await page.goto(base+'drift/#cv')
  await page.waitForSelector('article .controls input')
  for (const [voltage, expected] of [[-1,34],[1,36],[-10,30]]) {
   await page.locator('article .controls input').evaluateAll((fields, v)=>{
    fields[0].value=35
    fields[1].value=5
    fields[2].value=v
    fields[2].dispatchEvent(new Event('input'))
   },voltage)
   assert.equal(await page.locator('article #dot').evaluate(dot=>dot.style.left),expected+'%')
  }
  // The page can fit the viewport even when a short label wraps letter by letter.
  await page.goto(base+'drift/#lab')
  await page.waitForSelector('#trackSize')
  await page.evaluate(()=>document.fonts.ready)
  for(const width of [320,390,761,1051,1440]){
   await page.setViewportSize({width,height:960})
   const issues=await page.evaluate(()=>{
    const problems=[]
    for(const selector of ['.lab a[href="#form"]','#trackSize','#role','#span','#reply']){
     const el=document.querySelector(selector)
     const label=el.closest('label') || el
     const range=document.createRange()
     range.selectNodeContents(label.firstChild)
     const text=range.getBoundingClientRect()
     const field=el.getBoundingClientRect()
     if(range.getClientRects().length!==1 || label.scrollWidth>label.clientWidth+1 ||
        (el!==label && text.right>field.left+1 && text.bottom>field.top+1)) problems.push(selector)
    }
    if(document.documentElement.scrollWidth>innerWidth) problems.push('horizontal overflow')
    return problems
   })
   assert.deepEqual(issues,[], 'Melody Lab at '+width+'px: '+issues.join(', '))
  }
  for(const hash of ['all','lab','edit/phrase','mercy/leading']){
   await page.goto(base+'#'+hash)
   await page.waitForURL(base+'drift/#'+hash)
   await page.waitForSelector('article h1')
  }
  for(const path of ['', 'drift/']){
   await page.goto(base+path+'?from=rack#score-studio/2')
   await page.waitForURL(base+'score/?from=rack#score-studio/2')
   await page.waitForSelector('article .hot')
  }
  assert.deepEqual(errors,[])
  console.log('Site links, screenshots, layouts and legacy bookmarks passed')
 } finally {await browser.close()}
})()
