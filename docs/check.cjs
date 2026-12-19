const {chromium}=require('playwright');
const assert=require('node:assert/strict');
const path=require('node:path');
const {pathToFileURL}=require('node:url');
(async()=>{
 const browser=await chromium.launch({executablePath:process.env.BROWSER_EXE,headless:true});
 try {
  for(const file of ['docs/index.html','Patchport.html'])for(const width of [390,1440]){
   const page=await browser.newPage({viewport:{width,height:900}});
   const errors=[];
   page.on('pageerror',err=>errors.push(err.message));
   page.on('request',req=>{
    if(req.url().startsWith('http')||(file==='Patchport.html'&&req.url().startsWith('file:')&&req.resourceType()!=='document')) errors.push(req.url());
   });
   await page.context().setOffline(true);
   page.setDefaultTimeout(4000);
   const url=pathToFileURL(path.resolve(file)).href;
   await page.goto(url);
   await page.waitForSelector('article h1');
   const click=q=>page.locator(q).first().click();
   let count=0;
   for(const id of ['start','host','cv','out','notes','drums','mapping','recovery','credits']){
    await page.goto(url+'#'+id);
    await page.waitForFunction(id=>active.id===id,id);
    assert(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),file+' '+id+' '+width);
    if(await page.locator('article .figure').count()){
     for(const theme of ['light','dark']){
      await click('[data-action='+theme+']');
      await page.locator('article .figure img').evaluate(img=>img.decode());
      assert(await page.evaluate(()=>document.querySelector('article .figure img').naturalHeight>=760));
      const pins=page.locator('article .pin');
      for(let i=0;i<await pins.count();i++){
       const pin=pins.nth(i);
       await pin.click();
       assert.equal(await page.locator('.item.active').getAttribute('data-index'),String(i));
       assert(await pin.evaluate(el=>{
        const r=el.getBoundingClientRect(),p=el.parentElement.parentElement.getBoundingClientRect();
        return r.left>=p.left&&r.right<=p.right&&r.top>=p.top&&r.bottom<=p.bottom;
       }));
       count++;
      }
      if(await pins.count()){
       await click('article .item');
       assert.equal(await pins.first().getAttribute('aria-pressed'),'true');
       await click('[data-action=pins]');assert(!await pins.first().isVisible());
       await click('[data-action=pins]');
      }
     }
     await click('[data-action=zoom]');await click('#scale');await click('#scale');await click('#dismiss');
    }
    if(id==='drums'){
     await click('#hits button');await click('#hits button:nth-child(3)');
     assert.equal((await page.locator('#signals').innerText()).match(/10 V/g).length,2);
    }
    if(id==='mapping'){
     assert.equal(await page.locator('#answer').innerText(),'70%');
     await page.locator('#depth').fill('-20');
     assert.equal(await page.locator('#answer').innerText(),'30%');
     await page.selectOption('#mode',{label:'Direct CV'});
     assert.equal(await page.locator('#answer').innerText(),'100%');
    }
   }
   if(width<1000)await click('#menu');
   await page.fill('#search','Gate Out');
   await click('#results a[href^="#notes/"]');
   await page.waitForFunction(()=>active.id==='notes'&&point===3);
   if(process.env.CAPTURE_DIR){
    await page.goto(url+'#host');
    await page.waitForSelector('.item.active');
    await page.screenshot({path:path.join(process.env.CAPTURE_DIR,width+'.png')});
   }
   assert.deepEqual(errors,[]);
   console.log(file,width,count,'markers passed, no external requests');
   await page.close();
  }
 }finally{await browser.close()}
})().catch(err=>{console.error(err);process.exitCode=1});
