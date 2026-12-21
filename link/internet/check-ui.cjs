const fs=require('node:fs'),assert=require('node:assert/strict');
const {chromium}=require('playwright-core');
(async()=>{
 const browser=await chromium.launch({channel:'msedge',headless:true});
 try {
 const page=await browser.newPage({viewport:{width:560,height:670}});
 const kit='../../shared/kit/';
 const html=fs.readFileSync('src/ui.html','utf8').replace('@tokens@',fs.readFileSync(kit+'docs/tokens.css','utf8')).replace('@logo@',fs.readFileSync(kit+'assets/brand/signal-cult-dark.svg','utf8')).replace('@font@',fs.readFileSync(kit+'assets/brand/Oxanium-SemiBold.ttf').toString('base64'));
 await page.evaluate(()=>window.ipc={postMessage:s=>{window.last=JSON.parse(s);if(last.action==="ready")window.update(["done",""])}});
 await page.setContent(html);
 await page.evaluate(()=>document.fonts.ready);
 await page.screenshot({path:'target/Link.png'});
 await page.click('#go');
 assert.equal(await page.textContent('#state'),'Check setup');
 await page.fill('#key','test-key-for-layout-only');
 await page.click('#go');
 assert.equal(await page.evaluate(()=>last.host),true);
 await page.click('#go');
 assert.equal(await page.evaluate(()=>last.action),'stop');
 await page.evaluate(()=>update(['done','']));
 await page.click('#join');
 await page.fill('#address','192.0.2.1');
 await page.click('#go');
 assert.equal(await page.evaluate(()=>last.host),false);
 await page.evaluate(()=>{update(['joining']);update(['stream',true,true]);update(['stream',false,true])});
 assert.equal(await page.textContent('#state'),'Connected');
 await page.setViewportSize({width:400,height:600});
 assert(await page.evaluate(()=>document.documentElement.scrollWidth<=400));
 await page.evaluate(()=>update(['done','Timed out']));
 assert(await page.isEnabled('#host'));
 console.log('UI OK');
 } finally {await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
