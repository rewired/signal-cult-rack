// Run against the locally served shared/_site with NODE_PATH pointing to browser-testing.
const {chromium}=require('playwright-core');
const assert=require('node:assert/strict');
const url=process.argv[2]||'http://127.0.0.1:8776/';
(async()=>{
  const browser=await chromium.launch({
    ...(process.env.BROWSER_EXE?{executablePath:process.env.BROWSER_EXE}:{channel:'msedge'}),
    headless:true,args:['--enable-unsafe-swiftshader']
  });
  try {
    const tour=await browser.newPage({viewport:{width:1440,height:940}});
    const requests=new Set(), failures=[];
    tour.on('request',r=>{if(r.url().includes('/assets/3d/'))requests.add(r.url().split('/').pop())});
    tour.on('pageerror',e=>failures.push(e.message));
    tour.on('console',m=>{if(m.type()==='error')failures.push(m.text())});
    tour.on('response',r=>{if(r.status()>=400)failures.push(r.url())});
    await tour.goto(url);
    assert.equal(requests.size,0);
    await tour.keyboard.press('Tab');
    await tour.keyboard.press('Enter');
    assert.equal(await tour.evaluate(()=>document.activeElement.id),'main');
    await tour.click('.invocation .primary');
    await tour.waitForSelector('#view.loaded');
    const maps=['relief.webp','wipes.webp','contact.webp'];
    for(const file of maps)assert.ok(requests.has(file),file);
    assert.ok(requests.has('filtercult.glb')&&!requests.has('bulb.webm'));
    for(const [index,file] of [[.64,'filtercult.glb'],[2.28,'bulb.webm'],[3.92,'session-dark.webp']]){
      const chapter=({.64:'audio',2.28:'video',3.92:'link'})[index];
      await tour.click('.tour-top a[href="#'+chapter+'-tour"]');
      await tour.waitForFunction(n=>Math.abs(Number(document.querySelector('#view').dataset.progress)-n)<.002,index);
      await tour.waitForFunction(file=>performance.getEntriesByType('resource').some(r=>r.name.endsWith('/'+file)),file);
      assert.ok(requests.has(file),file);
      assert.equal(await tour.locator('.tour-words span:visible').count(),0);
      const assets=new Set([...requests].map(name=>name.split('?')[0]));
      for(const name of ['front.webp','control.webp'])assert.ok(assets.has(name),name);
      if(index===2.28){
        assert.ok(!requests.has('session-dark.webp'));
        for(const name of ['fractal-layout.json','fractal-dark.webp'])assert.ok(assets.has(name),name);
      }
    }
    await tour.locator('#still').scrollIntoViewIfNeeded();
    for(const name of ['silence','vespers','druckkammer']){
      if(name!=='silence')await tour.click('.next');
      await tour.waitForFunction(name=>{
        const image=document.querySelector('#still');
        return image.complete && image.naturalWidth>0 &&
          [name+'-720.webp',name+'-1080.webp','silence.webp'].some(file=>
            file.startsWith(name) && image.currentSrc.endsWith('/'+file));
      },name);
    }
    assert.deepEqual(failures,[]);
    console.log('Progressive loading and navigation OK');
    await tour.close();
    for(const clean of [true,false]){
      const page=await browser.newPage({viewport:{width:1440,height:940}});
      const seen=new Set();
      page.on('request',r=>{
        const file=r.url().split('/').pop();
        if(maps.includes(file))seen.add(file);
      });
      page.on('pageerror',e=>failures.push(e.message));
      const target=new URL(url);
      if(clean)target.searchParams.set('finish','clean');
      else await page.route('**/relief.webp',r=>r.abort());
      await page.goto(target.href);
      await page.click('.invocation .primary');
      await page.waitForSelector('#view.loaded');
      assert.equal(seen.size,clean?0:3);
      assert.deepEqual(failures,[]);
      console.log(clean?'Clean materials OK':'Missing map fallback OK');
      await page.close();
    }
    for(const width of [390,1440])for(const reduced of [true,false]){
      const page=await browser.newPage({viewport:{width,height:844},reducedMotion:reduced?'reduce':'no-preference'});
      const errors=[],assets=[];
      page.on('pageerror',e=>errors.push(e.message));
      page.on('request',r=>{if(r.url().includes('/assets/3d/'))assets.push(r.url())});
      if(!reduced)await page.addInitScript(()=>{
        const context=HTMLCanvasElement.prototype.getContext;
        HTMLCanvasElement.prototype.getContext=function(name,...args){
          return name==='webgl2'?null:context.call(this,name,...args);
        };
      });
      await page.goto(url+'#combined');
      await page.waitForSelector('#combined[open]');
      assert.equal(await page.locator('#combined a[href$=".vcvplugin"]').count(),4);
      assert.ok(await page.locator('.packages a').evaluateAll(cards=>
        cards.every(a=>getComputedStyle(a).textDecorationLine==='none')));
      await page.keyboard.press('Escape');
      await page.click('.invocation .primary');
      await page.waitForSelector('#tour.offline');
      for(const card of await page.locator('.tour-text article').all()){
        assert.ok(await card.locator('a[aria-haspopup]').isVisible());
        await card.locator('a[aria-haspopup]').click({timeout:4000});
        await page.waitForSelector('#combined[open]');
        await page.keyboard.press('Escape');
      }
      assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth+1));
      assert.deepEqual(errors,[]);
      assert.deepEqual(assets,[]);
      console.log(width,reduced?'reduced motion':'no WebGL','OK');
      await page.close();
    }
  }finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
