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
      const wires = [[179,332,241,66,'#00b56e'],[179,142,241,104,'#3695ef'],[543,142,241,218,'#00b56e']]
      const cables = wires.map(([x,y,u,v,color])=>
        '<path d="M'+x+' '+y+' Q'+(u+x)/2+' '+((v+y)/2+12)+' '+u+' '+v+'" stroke="'+color+'" stroke-opacity=".6" stroke-width="5" fill="none"/>'+
        [ [x,y],[u,v] ].map(([a,b])=>'<circle cx="'+a+'" cy="'+b+'" r="8" fill="#171717" stroke="'+color+'" stroke-width="5"/>').join(''))
      save('link/docs/panels/overview'+suffix,'<svg xmlns="http://www.w3.org/2000/svg" width="1140" height="760" viewBox="0 0 570 380" text-rendering="geometricPrecision">'+panels.join('')+cables.join('')+'</svg>')
    }
  } finally { await browser.close() }
}
render().catch(error=>{console.error(error);process.exitCode=1})
