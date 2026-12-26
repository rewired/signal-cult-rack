// Rebuild the panel texture and encoder positions from the same Rack export.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {chromium} = require('playwright-core');
const assets = path.resolve(__dirname, '../assets/3d');
const file = path.join(assets, 'fractal-layout.json');
const layout = JSON.parse(fs.readFileSync(file, 'utf8'));
const svg = fs.readFileSync(path.resolve(__dirname, '../../video/docs/panels/Fractal-dark.svg'));

(async()=>{
  const browser = await chromium.launch({executablePath:process.env.BROWSER_EXE,args:['--disable-gpu']});
  try {
    const page = await browser.newPage();
    const {centers, png, webp} = await page.evaluate(async data=>{
      const image = new Image();
      image.src = 'data:image/svg+xml;base64,' + data;
      await image.decode();
      const doc = new DOMParser().parseFromString(new TextDecoder().decode(
        Uint8Array.from(atob(data), c=>c.charCodeAt(0))), 'image/svg+xml');
      const centers = [...doc.querySelectorAll('circle[r="9"][transform]')].map(circle=>{
        const m = circle.transform.baseVal.consolidate().matrix;
        return [m.e, m.f];
      });
      const canvas = document.createElement('canvas');
      canvas.width = image.width;
      canvas.height = image.height;
      canvas.getContext('2d',{willReadFrequently:true}).drawImage(image, 0, 0);
      return {centers, png:canvas.toDataURL(), webp:canvas.toDataURL('image/webp',.98)};
    }, svg.toString('base64'));
    assert.equal(centers.length, 48);
    assert.equal(layout.params.length, centers.length);
    layout.params = centers.map(([x,y],i)=>{
      const [inputX,inputY] = layout.ports[i];
      assert.equal(y,inputY);
      assert.equal(x-inputX,106,'Fractal CV row '+i);
      return [x,y,layout.params[i][2]];
    });
    for(const [ext,data] of Object.entries({png,webp})){
      assert.ok(data.startsWith('data:image/'+ext+';base64,'));
      fs.writeFileSync(path.join(assets,'fractal-dark.'+ext), Buffer.from(data.split(',')[1],'base64'));
    }
    fs.writeFileSync(file, JSON.stringify(layout)+'\n');
  } finally { await browser.close(); }
})();
