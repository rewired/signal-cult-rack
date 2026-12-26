// Pass one or more local landing page URLs.
const {chromium} = require('playwright-core');
const assert = require('node:assert/strict');
(async()=>{
  const browser = await chromium.launch({
    ...(process.env.BROWSER_EXE ? {executablePath:process.env.BROWSER_EXE} : {channel:'msedge'}),
    args:['--enable-unsafe-swiftshader']
  });
  try {
    const urls = process.argv.slice(2);
    assert.ok(urls.length);
    for(const url of urls) for(const width of [1440,390]){
      const page = await browser.newPage({viewport:{width,height:840}});
      page.setDefaultTimeout(12000);
      await page.goto(url+'#video-tour');
      const trigger = page.locator('a[data-content="tour-credits"]');
      await trigger.waitFor();
      await page.waitForFunction(()=>document.querySelector('#view').width>300 && document.querySelector('.tour-loading').hidden);
      await page.evaluate(async()=>{
        let last = scrollY;
        for(let stable=0;stable<6;){
          await new Promise(requestAnimationFrame);
          stable = last===scrollY ? stable+1 : 0;
          last = scrollY;
        }
      });
      const position = await page.evaluate(()=>scrollY);
      await trigger.click();
      const dialog = page.locator('dialog.sc-license[open]');
      await dialog.waitFor();
      assert.equal(await dialog.locator('article h1').innerText(),'Signal Cult 3D credits');
      assert.ok(await dialog.locator('article p').count()>=6);
      assert.match(await dialog.innerText(), /Jolin Eurorack/);
      assert.ok(await dialog.locator('.sc-credits').evaluate(el=>el.clientWidth===el.scrollWidth));
      assert.ok(await dialog.locator('a').evaluateAll(links=>links.length>0 && links.every(a=>a.target==='_blank')));
      const buttons = dialog.locator('[data-credit-license]');
      assert.equal(await buttons.count(),3);
      assert.ok(await buttons.evaluateAll(items=>items.every(b=>b.scrollHeight<=b.clientHeight+1 && b.getBoundingClientRect().width>70)));
      for (let i=0;i<3;i++){
        await buttons.nth(i).click();
        const nested=page.locator('dialog[aria-labelledby="credit-license-title"]');
        await nested.waitFor();
        assert.ok((await nested.locator('.sc-credits').innerText()).length>500);
        await page.keyboard.press('Escape');
        await nested.waitFor({state:'detached'});
        assert.ok(await dialog.isVisible());
      }
      await page.keyboard.press('Escape');
      await dialog.waitFor({state:'detached'});
      assert.equal(page.url(),url+'#video-tour');
      const end = await page.evaluate(()=>scrollY);
      assert.ok(Math.abs(position-end)<2, 'Scroll changed from '+position+' to '+end);
      assert.ok(await trigger.evaluate(a=>a===document.activeElement));
      console.log(url,width,'credits OK');
      await page.close();
    }
  } finally { await browser.close(); }
})();
