/* Read the same chapter objects as the panel tour, including plugin-specific hooks. */
const fs = require('node:fs')
const path = require('node:path')
const { pathToFileURL } = require('node:url')
const { chromium } = (() => {
  try { return require('playwright') } catch { return require('playwright-core') }
})()

function chapter(id) {
  const panel = id === 'plate' && document.querySelector('article#plate')
  const article = panel || document.querySelector('#content')
  const p = panel ? {} : window.SCManual.getState().active
  if (!panel && p.id !== id) throw Error('Missing chapter ' + id)
  const plain = html => {
    const template = document.createElement('template')
    template.innerHTML = html || ''
    for (const br of template.content.querySelectorAll('br')) br.replaceWith(' ')
    return template.content.textContent.replace(/\s+/g,' ').trim()
  }
  const image = article.querySelector('.tour img[alt*="Rack view"], .panel img, img[alt*="Rack view"]')
  return {
    image: image?.getAttribute('src'),
    lead: (article.querySelector('p.lead') || article.querySelector('p'))?.textContent.trim(),
    exercise: plain(p.tryIt),
    docking: id === 'ScenesPlus' || id === 'ScenesPlus16'
      ? Array.from(article.querySelectorAll('h2')).find(h=>h.textContent==='Docking')
          ?.nextElementSibling?.textContent : null,
    points: (p.points || []).map((point,i) => {
      const offset = typeof point[2] === 'number' && typeof point[3] === 'number' ? 4 : 2
      return [point[offset], plain(point[offset+1]), p.pointIds?.[i] ?? i+1]
    })
  }
}

async function collect() {
  const browser = await chromium.launch({executablePath: process.env.BROWSER_EXE || undefined})
  try {
    const page = await browser.newPage({reducedMotion:'reduce'})
    await page.route(/^https?:/, route => route.abort())
    const results = {}
    for (const [slug, route] of Object.entries(JSON.parse(fs.readFileSync(0,'utf8')))) {
      const [chapterPath, id] = route.split('#')
      const [product,...sub] = chapterPath.split('/')
      const file = path.resolve(product, '_site', ...sub, 'index.html')
      await page.goto(pathToFileURL(file).href + '#' + id, {waitUntil:'domcontentloaded'})
      await page.waitForFunction(id => document.querySelector('article#plate') ||
        window.SCManual?.getState().active?.id === id, id, {timeout:5000})
      results[slug] = await page.evaluate(chapter, id)
    }
    process.stdout.write(JSON.stringify(results))
  } finally { await browser.close() }
}
collect().catch(error => { console.error(error); process.exitCode = 1 })
