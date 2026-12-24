const fs=require('fs'), assert=require('node:assert/strict')
const {chromium}=(()=>{try{return require('playwright')}catch{return require('playwright-core')}})()
const job=process.argv[2]
const reg=JSON.parse(fs.readFileSync(job+'/src/shared/kit/docs/products.json'))
const home=reg.homeUrl
const delta=JSON.parse(fs.readFileSync(job+'/source.json'))
async function test(){
 const browser=await chromium.launch({executablePath:process.env.BROWSER_EXE})
 try{
 const context=await browser.newContext()
 const page=await context.newPage()
 const goto=async(url)=>{const r=await page.goto(url,{waitUntil:'domcontentloaded',timeout:60000});assert(r.ok(),url+' '+r.status())}
 for(const width of [390,1440]){
  await page.setViewportSize({width,height:900})
  await goto(home+'?version='+delta.source.slice(0,8))
  assert.equal(await page.locator('a[data-build][href*="v'+delta.rack+'"]').count(),4)
  await page.locator('#tour').scrollIntoViewIfNeeded()
  await page.locator('#tour canvas').first().waitFor({state:'visible',timeout:30000})
  for(const [product,suffix] of [['audio','drift/#lab'],['audio','filtercult/#lab'],['audio','plate/'],['video','#FormatMaster/12'],['link','?from=rack#start-de'],['patchport','#drums']]){
   const old=reg.products[product].legacySiteUrl
   const dest=home+product+'/'+(suffix=='plate/'?'#plate':suffix.replace('#start-de','#start'))
   await goto(old+suffix)
   await page.waitForURL(dest,{timeout:30000})
   if(suffix=='plate/')assert.match(await page.innerText('#plate'),/Plate 4P/)
   else{
    await page.waitForFunction(()=>window.SCManual?.getState()?.active?.id)
    const s=await page.evaluate(()=>{let s=SCManual.getState();return [s.active.id,s.point,s.lang]})
    assert.equal(s[0],dest.split('#')[1].split('/')[0])
    if(product=='video')assert.equal(s[1],11)
    if(product=='link')assert.equal(s[2],'de')
   }
  }
  for(const old of [reg.legacyHomeUrl,'https://rewired.github.io/signal-cult-vcv/']){
   await goto(old+'?from=legacy#tour')
   await page.waitForURL(home+'?from=legacy#tour')
  }
  await goto(reg.legacyHomeUrl+'video/?from=rack#Scenes')
  await page.waitForURL(home+'video/?from=rack#Scenes')
  await page.waitForFunction(()=>window.SCManual?.getState()?.active?.id==='Scenes')
  await goto(home+'audio/plate/?from=rack')
  await page.waitForURL(home+'audio/?from=rack#plate')
  await goto(home+'patchport/download/')
  assert.match(await page.locator("a.download").getAttribute("href"),/patchport-v.*vcvplugin$/)
  console.log('PASS',width,'tour, downloads, legacy redirects, fragments, languages')
 }
 }finally{await browser.close()}
}
test().catch(e=>{console.error(e);process.exitCode=1})
