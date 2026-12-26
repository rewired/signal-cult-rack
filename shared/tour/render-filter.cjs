// The manual embeds the Rack OLED capture and the panel print in one SVG.
const fs=require('node:fs');
const path=require('node:path');
const {chromium}=require('playwright-core');
(async()=>{
  const browser=await chromium.launch(process.env.BROWSER_EXE?{executablePath:process.env.BROWSER_EXE}:{channel:'msedge'});
  try{
    const page=await browser.newPage();
    const svg=fs.readFileSync(path.resolve(__dirname,'../../audio/docs/filtercult/panels/filter-dark.svg'),'utf8');
    const assets=await page.evaluate(async source=>{
      const root=new DOMParser().parseFromString(source,'image/svg+xml').documentElement;
      const layer=root.children[1],parts=[...layer.children];
      const display=layer.querySelector('image[width="310"]');
      const logo=layer.querySelector('svg[x="20"]');
      if(!display||!logo)throw Error('Check Filter Rite panel structure');
      const capture=display.href.baseVal;
      // The plate and printed legends remain. Three.js supplies screws, controls and ports.
      for(const node of [...parts.slice(1,parts.indexOf(logo)),...parts.slice(parts.indexOf(display))])node.remove();
      async function render(src,width,height){
        const img=new Image();
        img.src=src;await img.decode();
        const canvas=document.createElement('canvas');
        canvas.width=width||img.naturalWidth;canvas.height=height||img.naturalHeight;
        canvas.getContext('2d').drawImage(img,0,0,canvas.width,canvas.height);
        return canvas.toDataURL('image/webp',.98).split(',')[1];
      }
      root.setAttribute('width',2700);root.setAttribute('height',2280);
      const url=URL.createObjectURL(new Blob([new XMLSerializer().serializeToString(root)],{type:'image/svg+xml'}));
      return {front:await render(url),screen:await render(capture)};
    },svg);
    for(const [name,data] of Object.entries(assets))
      fs.writeFileSync(path.resolve(__dirname,'../assets/3d/'+name+'.webp'),Buffer.from(data,'base64'));
  }finally{await browser.close()}
})();
