const assert=require('node:assert')
const {chromium}=(()=>{
 try {return require('playwright')}
 catch(error){
  if(error.code!=='MODULE_NOT_FOUND')throw error
  return require('playwright-core')
 }
})()
;(async()=>{
 const b=await chromium.launch({executablePath:process.env.BROWSER_EXE})
 try{
 const p=await b.newPage({viewport:{width:1366,height:900}})
 p.setDefaultTimeout(4000)
 const errors=[]
 p.on('pageerror',e=>errors.push(e.message))
 await p.goto(process.env.FILTER_MANUAL_URL||require('node:url').pathToFileURL(process.cwd()+'/FilterRite.html').href)
 await p.evaluate(()=>document.fonts.ready)
 assert.equal(await p.locator('.manual-cover, .tour').count(),0)
 assert(await p.locator('#content .setup').isVisible())
 await p.click('.begin a[href="#tour"]')
 await p.waitForSelector('article .hot')
 assert.equal(await p.locator('.manual-cover, #content .setup, #content .begin').count(),0)
 await p.screenshot({path:'build/manual.png'})
 await p.click('[data-action=light]');await p.click('#next')
 assert.match(await p.textContent('.item.active'),/Models and lists$/)
 assert.equal(await p.getAttribute('html','lang'),'en')
 await p.click('.detail a[href="#browser"]')
 await p.waitForFunction(()=>SCManual.getState().active.id==='browser')
 assert.equal(await p.locator('.hot').count(),14)
 await p.click('.hot[title="My tags"]')
 assert.match(await p.textContent('.detail'),/Enter/)
 await p.click('#browser a[href="#lists"]')
 await p.waitForFunction(()=>SCManual.getState().active.id==='lists')
 assert.equal(await p.locator('.hot').count(),15)
 await p.click('.hot[title="Next step"]')
 assert.match(await p.textContent('.detail'),/01 \/ 08/)
 await p.click('.hot[title="Use list"]')
 assert.match(await p.textContent('.detail'),/displayed step/)
 await p.click('#lists a[href="#steps"]')
 await p.waitForFunction(()=>SCManual.getState().active.id==='steps')
 await p.evaluate(()=>{location.hash='tour'})
 await p.waitForFunction(()=>SCManual.getState().active.id==='tour')
 await p.click('.hot[title="CV inputs"]')
 assert.match(await p.textContent('.detail'),/signed Influence/)
 await p.click('.hot[title="Step editor"]')
 await p.click('.detail a[href="#steps"]')
 await p.waitForFunction(()=>SCManual.getState().active.id==='steps')
 assert.equal(await p.locator('.hot').count(),13)
 await p.click('.hot[title="On exit"]')
 assert.match(await p.textContent('.detail'),/step you are leaving/)
 await p.click('.hot[title="Use list"]')
 assert.match(await p.textContent('.detail'),/highlighted row/)
 assert.match(await p.innerText('#content'),/Buzz \/ Ladder/)
 for(const phrase of ['Ctrl+right-click','Ctrl + Shift + right-click','Ctrl+Alt+right click']){
  await p.fill('input[type=search]',phrase)
  for (const id of ['plot','voices'])assert.equal(await p.locator('#results a[href="#'+id+'"]').count(),1)
 }
 await p.locator('#results a').last().click()
 await p.waitForURL('**#voices')
 await p.waitForFunction(()=>SCManual.getState().active.id==='voices')
 await p.fill('#search','Soft 2-Pole')
 assert.match(await p.innerText('#results a[href="#lab/59"]'),/Soft 2-Pole$/)
 for(const query of ['CMOS Buzz','Wasp']){
  await p.fill('#search',query)
  assert.match(await p.innerText('#results a[href="#lab/60"]'),/CMOS Buzz$/)
 }
 await p.click('#results a[href="#lab/60"]')
 await p.waitForSelector('#description h2:text-is("CMOS Buzz")')
 assert.match(await p.innerText('#models .selected'),/CMOS Buzz$/)
 assert.match(await p.innerText('#description'),/EDP Wasp .*digital CMOS inverters/)
 assert.match(await p.innerText('#description'),/B \(Bias\)/)
 await p.fill('input[type=search]','Karplus')
 await p.click('#results a[href^="#lab/"]')
 await p.waitForSelector('#description h2:text-is("Karplus-Strong")')
 await p.click('#dry');await p.click('#wet')
 await p.evaluate(async()=>{
  for(let i=0;i<81;i++){
    choose(i)
    const trace=document.querySelector('#trace')
    if(!document.querySelector('#models .selected')||!trace.parentNode.getAttribute('aria-label').includes(document.querySelector('#description h2').textContent))throw Error(i)
    if(trace.getAttribute('d').split(' L').length!==411||trace.getBBox().width!==410||trace.getBBox().y<4||trace.getBBox().y+trace.getBBox().height>136)throw Error('curve '+i)
  }
  choose(7)
  const lp=document.querySelector('#trace').getAttribute('d')
  document.querySelector('#dry').click()
  if(lp!==document.querySelector('#trace').getAttribute('d'))throw Error('dry')
  document.querySelector('#forward').click()
  if(lp===document.querySelector('#trace').getAttribute('d'))throw Error('next')
  choose(7)
  for(const src of [...clips,new DOMParser().parseFromString(SCManual.getState().pages.find(p=>p.id==='notes').body,'text/html').querySelector('audio').getAttribute('src')]){
    const a=new Audio(src)
    await new Promise((ok,no)=>{a.oncanplay=ok;a.onerror=no})
  }
 })
 await p.screenshot({path:'build/lab.png'})
 const fs=require('node:fs')
 for (const [chapter,file,folder] of [
   ['start','FilterRite.vcv','examples/filtercult/'],
   ['start','signal cult.vcvm','../shared/kit/docs/'],
   ['notes','Chord.vcv','examples/filtercult/']
 ]) {
   await p.evaluate(id=>{location.hash=id},chapter)
   const [download]=await Promise.all([
     p.waitForEvent('download'),p.click('a[download="'+file+'"]')
   ])
   assert.equal(download.suggestedFilename(),file)
   assert.ok(fs.readFileSync(await download.path()).equals(fs.readFileSync(folder+file)),file)
 }
 for(let id=71;id<81;id++){
   await p.evaluate(()=>{location.hash='browser'})
   const link=p.locator('#browser a[href="#lab/'+id+'"]')
   const title=(await link.innerText()).split(' · ')[1]
   await link.click()
   await p.waitForFunction(title=>document.querySelector('#description h2')?.textContent===title,title)
 }
 for(const w of [1366,390]){
  await p.setViewportSize({width:w,height:844})
  for(const id of await p.evaluate(()=>SCManual.getState().pages.map(x=>x.id))){
   await p.evaluate(id=>{location.hash=id},id)
   await p.waitForFunction(id=>SCManual.getState().active.id===id,id)
   assert(await p.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),id+w)
   if(w===390&&id==='tour')await p.screenshot({path:'build/mobile.png'})
  }
 }
 assert.deepEqual(errors,[])
 console.log('OK: 81 models, 83 audio files, desktop and mobile')
 }finally{await b.close()}
})()
