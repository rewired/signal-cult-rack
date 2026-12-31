// Run against the same loopback server and exact project prefix as preview.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const { createHash } = require('node:crypto')
const { chromium } = (() => {
  try { return require('playwright') } catch { return require('playwright-core') }
})()
const [origin, config] = process.argv.slice(2)
const {routes, publicHome, legacyHome, types, manuals, manifest} = JSON.parse(fs.readFileSync(config))
const [prefix, ...products] = Object.values(routes)
const base = origin + prefix
const pending = Object.keys(manifest)
const links = new Set()

async function crawl() {
  while (pending.length) {
    const name = pending.pop()
    const url = base + name.split('/').map(encodeURIComponent).join('/')
    if (manifest[name].redirect) {
      const shortcut = await fetch(url+'?from=rack', {redirect:'manual'})
      assert.equal(shortcut.status,302,name)
      assert.equal(shortcut.headers.get('location'),manifest[name].redirect.replace('#','?from=rack#'),name)
      continue
    }
    const res = await fetch(url, {redirect:'error'})
    assert.equal(res.status, 200, name)
    const type = types[name.split('.').pop()] || 'application/octet-stream'
    assert.equal(res.headers.get('content-type').split(';')[0], type, name)
    const data = Buffer.from(await res.arrayBuffer())
    assert.equal(createHash('sha256').update(data).digest('hex'), manifest[name].sha256, name)
    if (name.endsWith('.css')) {
      for (const [,url] of data.toString().matchAll(/url\(\s*["']?([^"')]+)["']?\s*\)/g)) {
        if (!url.startsWith('data:')) links.add(new URL(url,res.url).href)
      }
    }
  }
}

async function moduleChecks(browser) {
  const page = await browser.newPage({javaScriptEnabled:false, viewport:{width:390,height:844}})
  const paths = Object.keys(manifest).filter(name=>/^modules\/[^/]+\/index\.html$/.test(name))
  assert(paths.length, 'Missing module pages')
  await page.goto(base+'modules/')
  const entries = await page.locator('.reference li a').evaluateAll(nodes=>nodes.map(a=>a.href))
  assert.deepEqual(entries.sort(),paths.map(path=>base+path.replace(/index.html$/,'')).sort())
  const sitemap = new Set((await (await page.request.get(base+'sitemap.txt')).text()).trim().split('\n'))
  for (const url of entries) {
    await page.goto(url, {waitUntil:'domcontentloaded'})
    const canonical = publicHome + url.slice(base.length)
    assert(sitemap.has(canonical), url)
    assert.equal(await page.locator('link[rel=canonical]').getAttribute('href'), canonical)
    assert.equal(await page.locator('h1').count(),1,url)
    await page.locator('aside img').evaluate(img=>img.decode())
    assert(await page.evaluate(()=>document.documentElement.scrollWidth <= innerWidth+1),url)
    const target = await page.locator('aside a').first().evaluate(a=>a.href)
    assert(target.startsWith(base) && new URL(target).hash, target)
    assert(Object.hasOwn(manifest,new URL(target).pathname.slice(prefix.length)+'index.html'),target)
  }
  await page.close()
  console.log('PASS static module pages, panels and canonical URLs without JavaScript: '+paths.length)
}

async function browserChecks(browser, width) {
  const page = await browser.newPage({viewport:{width,height:940}, serviceWorkers:'block'})
  const errors = []
  page.on('pageerror', e => errors.push(e.message))
  page.on('response', r => { if (r.status() >= 400) errors.push(r.url()) })
  await page.route(/^https?:/, route => {
    const url = route.request().url()
    if (url.startsWith(origin + '/')) return route.continue()
    errors.push(url)
    return route.abort()
  })
  const chapters = new Map()
  for (const path of ['', 'audio/', ...manuals.map(m=>m+'/')]) {
    const url = base + path
    await page.goto(url)
    await page.evaluate(()=>document.fonts.ready)
    assert(await page.evaluate(()=>document.documentElement.scrollWidth <= innerWidth+1), url)
    if (!path) {
      for (const product of products) {
        assert(await page.locator('a[href="'+product+'"]:visible').count(), product)
      }
    } else {
      const home = page.locator('a[href="'+prefix+'"]:visible').first()
      assert(await home.isVisible(), 'Missing home link ' + url)
    }
    const ids = await page.evaluate(()=>window.SCManual?.getState().pages.map(p=>p.id) ||
      [...document.querySelectorAll('[id]')].map(e=>e.id))
    chapters.set(url, ids)
    if (width === 390 && path && path !== 'audio/') {
      await page.click('#menu')
      await page.waitForSelector('#side.open')
      await page.click('#close')
      await page.waitForSelector('#side.open',{state:'detached'})
    }
    const canonical = await page.locator('link[rel=canonical]').getAttribute('href', {timeout: 200}).catch(()=>null)
    assert.equal(canonical, publicHome+path, 'Missing or incorrect canonical URL at '+url)
    const refs = await page.evaluate(()=>[...document.querySelectorAll('a[href],link[href]:not([rel=canonical]),[src],[poster]')]
      .flatMap(el=>['href','src','poster'].map(a=>el.getAttribute(a))).filter(Boolean)
      .filter(s=>!s.startsWith('data:') && !s.startsWith('blob:')).map(s=>new URL(s,location.href).href))
    refs.forEach(s=>links.add(s))
  }
  for (const href of links) {
    const u = new URL(href)
    if (u.origin !== origin) {
      assert(![...Object.keys(routes), publicHome, legacyHome].some(r=>href.startsWith(r)), 'Escaped preview: '+href)
      continue
    }
    assert(href.startsWith(base), href)
    const name = decodeURIComponent(u.pathname.slice(prefix.length))
    assert(Object.hasOwn(manifest,name+(name.endsWith('/') || !name?'index.html':'')),href)
    if (u.hash && chapters.has(origin+u.pathname)) {
      const chapter = u.hash.slice(1).split('/')[0].replace(/-de$/,'')
      assert(chapters.get(origin+u.pathname).includes(chapter),href)
    }
  }
  const tests = [
    ['audio','drift/#lab'], ['audio','filtercult/#lab'], ['audio','plate/'],
    ['video','#FormatMaster/12'], ['link','?from=rack#start-de'], ['patchport','#drums']
  ]
  for (const [product, suffix] of tests) {
    const folder = prefix+product+'/'
    const old = Object.keys(routes).find(key=>routes[key]===folder)
    await page.goto(origin+new URL(old).pathname+suffix)
    const expected = suffix==='plate/' ? '#plate' : suffix.replace('#start-de','#start')
    await page.waitForURL(origin+folder+expected)
    if (expected==='#plate') {
      assert.match(await page.innerText('#plate'), /Plate 4P/)
    } else {
      const state = await page.evaluate(()=>{
        const s = SCManual.getState()
        return [s.active.id, s.point, s.lang]
      })
      assert.equal(state[0], expected.split('#')[1].split('/')[0])
      if (product==='video') assert.equal(state[1],11)
      if (product==='link') assert.equal(state[2],'de')
    }
  }
  await page.goto(base+'audio/plate/?from=rack')
  await page.waitForURL(base+'audio/?from=rack#plate')
  await page.goto(base+'audio/?from=rack#lab')
  await page.waitForURL(base+'audio/drift/?from=rack#lab')
  await page.goto(base+'audio/')
  await page.click('nav a[href="'+prefix+'"]')
  await page.waitForURL(base)
  assert.deepEqual(errors,[])
  const missing = await page.goto(base+'missing/chapter/')
  assert.equal(missing.status(),404)
  assert(await page.locator('a[href="'+prefix+'"]').isVisible())
  await page.close()
  console.log('PASS navigation, legacy URLs, mobile/desktop layout and 404 @'+width)
}

;(async()=>{
  await Promise.all(Array.from({length:6},crawl))
  console.log('PASS HTTP, MIME and SHA-256 for '+Object.keys(manifest).length+' files')
  const browser = await chromium.launch({executablePath:process.env.BROWSER_EXE})
  try {
    await moduleChecks(browser)
    for (const width of [390,1440]) await browserChecks(browser,width)
  } finally { await browser.close() }
})().catch(err=>{console.error(err);process.exitCode=1})

