const {chromium} = require('playwright-core')
const fs = require('node:fs')
const path = require('node:path')

function save(file, svg) {
  fs.mkdirSync(path.dirname(file),{recursive:true})
  fs.writeFileSync(file, svg+'\n')
}

async function render() {
  const jobs = JSON.parse(fs.readFileSync(0,'utf8'))
  const browser = await chromium.launch({executablePath:process.env.BROWSER_EXE})
  try {
    const page = await browser.newPage()
    await page.addScriptTag({path:path.join(__dirname,'../panel.js')})
    const link = {}
    for (const job of jobs) {
      const svg = await page.evaluate(({layout,theme})=>{
        document.body.replaceChildren()
        const panel = SCPanel.mount(document.body,layout,{dark:theme==='dark'})
        if (layout.model === 'TextCue') {
          for (const label of panel.svg.querySelectorAll('text')) {
            if (['TRIG','PROG','ACTV'].includes(label.textContent))
              label.setAttribute('fill',theme==='dark'?'#252525':'#efefed')
          }
        }
        if (layout.model === 'ColorRamp') {
          // Keep the numbers clear of the ferrules in the 28-unit rows.
          for (const label of panel.svg.querySelectorAll('text')) {
            if (!/^\d+$/.test(label.textContent)) continue
            const i = Number(label.textContent)-1
            label.setAttribute('transform','translate('+(i%2?342:274)+' '+(70+28*Math.floor(i/2))+')')
            label.setAttribute('y','2.38')
          }
          panel.svg.querySelector('rect[width="76"][height="232"]').setAttribute('height','224')
        }
        panel.svg.setAttribute('text-rendering','geometricPrecision')
        panel.svg.removeAttribute('font-family')
        // Keep the module's signal rings above the socket ferrule.
        for (const ring of panel.svg.querySelectorAll('circle[stroke]')) {
          if (ring.getAttribute('cx')==='11.85' && ring.getAttribute('cy')==='11.85') panel.overlay.append(ring)
        }
        return panel.serialize({scale:2,fontFace:layout[theme].fontFace})
      },job)
      save(job.path,svg)
      if (job.path.startsWith('link/')) link[path.basename(job.path)] = svg
    }
    for (const theme of ['dark','light']) for (const state of ['','-offline']) {
      const suffix = state+'-'+theme+'.svg'
      const panels = ['session','send','receive'].map((name,i)=>{
        const x = [0,210,390][i], w = i ? 180 : 210
        return link[name+suffix].replace(/^<svg [^>]+>/,'<svg x="'+x+'" width="'+w+'" height="380" viewBox="0 0 '+w+' 380">')
      })
      // Route through the seams and row gaps, away from channel names and meters.
      const wires = [
        [179,332,241,66,'#00b56e','C230 331 184 68 241 66'],
        [179,142,241,104,'#3695ef','Q211 136 241 104'],
        [543,142,241,218,'#00b56e','Q543 160 525 160 H404 Q390 160 390 174 V184 Q390 198 376 198 H261 Q241 198 241 218']
      ]
      const cables = wires.map(([x,y,u,v,color,route])=>
        '<path d="M'+x+' '+y+' '+route+'" stroke="'+color+'" stroke-opacity=".72" stroke-width="4" fill="none"/>'+
        [ [x,y],[u,v] ].map(([a,b])=>'<circle cx="'+a+'" cy="'+b+'" r="8" fill="#171717" stroke="'+color+'" stroke-width="5"/>').join(''))
      save('link/docs/panels/overview'+suffix,'<svg xmlns="http://www.w3.org/2000/svg" width="1140" height="760" viewBox="0 0 570 380" text-rendering="geometricPrecision">'+panels.join('')+cables.join('')+'</svg>')
    }
  } finally { await browser.close() }
}
render().catch(error=>{console.error(error);process.exitCode=1})
