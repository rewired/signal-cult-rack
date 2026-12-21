// Inspect archived pages and static forwarding documents without contacting public hosts.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const { chromium } = (() => {
  try { return require('playwright') } catch { return require('playwright-core') }
})()
const [job, delivery] = process.argv.slice(2)
const read = file => JSON.parse(fs.readFileSync(file))
const registry = read(path.join(job,'src/shared/kit/docs/products.json'))
const plan = read(path.join(delivery,'delivery.json'))
const manifest = fs.readFileSync(path.join(job,'manifest.json'))
assert.equal(require('node:crypto').createHash('sha256').update(manifest).digest('hex'),plan.manifest)
const home = registry.homeUrl
const paths = [
  ['audio','','?from=rack#lab','drift/?from=rack#lab'],
  ['audio','drift/','#lab'], ['audio','filtercult/','#lab'],
  ['audio','plate/','?from=rack#tour','?from=rack#plate'],
  ['video','','#FormatMaster/12'], ['link','','?from=rack#start-de','?from=rack#start'],
  ['patchport','','#drums']
]
async function anchors(page,url) {
  await page.goto(url)
  await page.waitForSelector('article h1')
  return page.evaluate(()=>SCManual.getState().pages.flatMap(p=>[
    '#'+p.id, ...(p.points || []).map((_,i)=>'#'+p.id+'/'+(p.pointIds?.[i] ?? i+1))
  ]))
}

;(async()=>{
  const browser = await chromium.launch({executablePath:process.env.BROWSER_EXE})
  try {
    const report = {}
    for (const width of [390,1440]) {
      const page = await browser.newPage({viewport:{width,height:900},serviceWorkers:'block'})
      let historical = false
      const errors = []
      page.on('pageerror',e=>errors.push(e.message))
      await page.route('**/*',async route=>{
        const url = new URL(route.request().url())
        const product = Object.values(registry.products).find(p=>url.href.startsWith(p.siteUrl))
        const base = product?.siteUrl || home
        if (!url.href.startsWith(base)) {
          errors.push(url.href)
          return route.abort()
        }
        let name = decodeURIComponent(url.pathname.slice(new URL(base).pathname.length))
        if (name.endsWith('/') || !name) name += 'index.html'
        const root = product ? path.join(delivery, historical && name.endsWith('.html')?'originals':'',
          new URL(base).pathname.slice(1)) : path.join(job,'site')
        const file = path.resolve(root,name)
        if (!file.startsWith(path.resolve(root)+path.sep) || !fs.existsSync(file)) {
          errors.push(name)
          return route.abort()
        }
        return route.fulfill({path:file})
      })
      for (const [id,folder,query,after] of paths) {
        const old = registry.products[id].siteUrl+folder
        const current = home+id+'/'
        if (width===390 && !(id==='audio' && (folder==='' || folder==='plate/'))) {
          historical = true
          const before = await anchors(page,old)
          historical = false
          const available = new Set(await anchors(page,current+folder))
          report[old] = {anchors:before.length,missing:before.filter(a=>!available.has(a))}
        }
        await page.goto(old+query)
        await page.waitForURL(current+(after ?? folder+query),{timeout:10000})
      }
      assert.deepEqual(errors,[])
      await page.close()
      console.log('PASS static forwarding at '+width)
    }
    fs.writeFileSync(path.join(delivery,'historical-anchors.json'),JSON.stringify(report,null,2))
    for (const [url,entry] of Object.entries(report)) {
      console.log(url,entry.anchors)
      assert.deepEqual(entry.missing,[],url)
    }
  } finally { await browser.close() }
})().catch(err=>{console.error(err); process.exitCode=1})
