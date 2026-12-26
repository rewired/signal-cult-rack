// Run against the generated Docs site. No external requests or downloads.
const {chromium}=require('playwright-core')
const assert=require('node:assert/strict')
;(async()=>{
  const browser=await chromium.launch(process.env.BROWSER_EXE?{executablePath:process.env.BROWSER_EXE}:{channel:'msedge'})
  try {
    const url=new URL(process.argv[2])
    for(const [platform,architecture,expected] of [
      ['Windows','x86','win-x64'],['macOS','x86','mac-x64'],
      ['macOS','arm','mac-arm64'],['Linux','x86','lin-x64'],['Linux','arm',null]
    ]){
      const page=await browser.newPage({viewport:{width:expected==='mac-arm64'?390:1440,height:840},reducedMotion:'reduce'})
      page.setDefaultTimeout(15000)
      await page.route('**/*',r=>new URL(r.request().url()).origin===url.origin?r.continue():r.abort())
      await page.addInitScript(({platform,architecture})=>{
        window.requests=0
        Object.defineProperty(navigator,'userAgentData',{value:{
          platform,mobile:false,getHighEntropyValues:async()=>{
            window.requests++
            return {architecture,bitness:'64'}
          }
        }})
      },{platform,architecture})
      await page.goto(url.href+'#combined',{waitUntil:'domcontentloaded'})
      const dialog=page.locator('#combined[open]')
      await dialog.waitFor()
      assert.equal(await dialog.locator('[data-build]').count(),4)
      assert.equal(await page.evaluate(()=>window.requests),0)
      await dialog.locator('#detect-platform').click()
      await page.waitForFunction(()=>!document.querySelector('#detect-platform').disabled)
      assert.equal(await page.evaluate(()=>window.requests),1)
      assert.equal(await dialog.evaluate(el=>el.querySelector('.suggested')?.dataset.build??null),expected)
      assert.ok(await dialog.evaluate(el=>el.scrollWidth<=el.clientWidth+1))
      await page.keyboard.press('Escape')
      await dialog.waitFor({state:'hidden'})
      await page.close()
    }
    console.log('PASS explicit platform detection, all four builds and unsupported architecture')
  }finally{await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1})
