// SVG panel parts in Rack coordinates. All asset references stay inside this instance.
const SCPanel = (() => {
  const ns = 'http://www.w3.org/2000/svg'
  let serial = 0
  function add(parent, tag, attrs = {}, text) {
    const node = document.createElementNS(ns, tag)
    for (const [k,v] of Object.entries(attrs)) node.setAttribute(k, v)
    if (text !== undefined) node.textContent = text
    parent.append(node)
    return node
  }

  function mount(host, layout, {dark = true, angles = [], titleX = 20} = {}) {
    const id = 'scp' + (++serial) + '-'
    const {width, height} = layout
    const svg = add(host, 'svg', {viewBox:'0 0 '+width+' '+height, 'aria-label':layout.title,
      role:'group', 'font-family':'Arial, sans-serif', style:'display:block;width:100%;user-select:none'})
    const defs = add(svg,'defs')
    const body = add(svg,'g')
    const print = add(svg,'g',{'text-anchor':'middle','dominant-baseline':'central'})
    const hardware = add(svg,'g')
    const overlay = add(svg,'g')
    const use = (parent,name,x,y) => add(parent,'use',{href:'#'+id+name,x,y})
    const disc = (parent,r,fill,cy=0) => add(parent,'circle',{r,cy,fill})
    function gradient(name, colors, diagonal=false) {
      const g = add(defs,'linearGradient',{id:id+name,x1:diagonal?'20%':'0%',x2:diagonal?'80%':'0%',y2:'100%'})
      colors.forEach((c,i)=>add(g,'stop',{offset:i/(colors.length-1),'stop-color':c}))
      return 'url(#'+id+name+')'
    }
    function asset(source, key, x, y, h) {
      const doc = new DOMParser().parseFromString(source,'image/svg+xml')
      const root = document.importNode(doc.documentElement,true)
      const bounds = root.getAttribute('viewBox').split(/[, ]+/).map(Number)
      const w = h*bounds[2]/bounds[3]
      const prefix = id+key+'-'
      for (const node of [root,...root.querySelectorAll('*')]) {
        if (node.id) node.id = prefix+node.id
        for (const attr of node.attributes) {
          if (attr.value.includes('url(#')) attr.value = attr.value.replaceAll('url(#','url(#'+prefix)
          if (attr.localName==='href' && attr.value.startsWith('#')) attr.value='#'+prefix+attr.value.slice(1)
        }
      }
      for (const [k,v] of Object.entries({x,y,width:w,height:h,'aria-hidden':true})) root.setAttribute(k,v)
      body.append(root)
      return w
    }
    function socket(name,black) {
      // Original concentric ferrule and insulator, normalized to the port widget diameter.
      const port=add(defs,'g',{id:id+name})
      disc(port,12,'#0005',.7)
      disc(port,11.8,gradient(name+'-outer',black?['#85858a','#252529','#0a0a0b']:['#fff','#c8c8c9','#727276']))
      disc(port,10.6,black?'#18181a':'#eeeef0')
      disc(port,9.3,gradient(name+'-well',black?['#09090a','#535356']:['#747479','#fafafa']))
      disc(port,7.8,'#0b0b0d')
      disc(port,6.6,gradient(name+'-inner',['#09090a','#343438']))
      disc(port,5.35,'#050506')
    }
    socket('black',true)
    socket('silver',false)
    const cap=add(defs,'g',{id:id+'cap'})
    disc(cap,1,gradient('skirt',['#282a2d','#070709'],true))
    disc(cap,.89,gradient('rim',['#c3c5c8','#252629'],true))
    disc(cap,.82,gradient('face',['#484b50','#1e2024'],true))

    function theme(isDark) {
      dark=isDark
      const assets=layout[dark?'dark':'light']
      svg.style.setProperty('--sc-track',dark?'#303030':'#777')
      svg.style.setProperty('--sc-ink',dark?'#efefed':'#252525')
      body.replaceChildren()
      asset(assets.face,'face',0,0,height)
      if (assets.drawing) {
        // Trusted, local NanoVG export. This layer includes the native print and screws.
        const doc = new DOMParser().parseFromString('<svg xmlns="http://www.w3.org/2000/svg">'+assets.drawing+'</svg>', 'image/svg+xml')
        if (doc.querySelector('parsererror')) throw Error('Invalid panel drawing for '+layout.model)
        for (const node of doc.documentElement.children) body.append(document.importNode(node,true))
      } else {
        const logoWidth=asset(assets.logo,'logo',titleX,6,30)
        const color=dark?'#f4f4f4':'#141414'
        add(body,'text',{x:titleX+logoWidth+7,y:25.3,fill:color,'font-size':12.2,
          'font-family':'Ox, Oxanium, sans-serif','font-weight':600,'letter-spacing':.8},layout.title)
        if (layout.footer) {
          const footer=add(body,'text',{y:height-9,fill:color,'font-size':7.5,'font-weight':700,
            'letter-spacing':1.1,'dominant-baseline':'central'},layout.footer)
          const left=(width-footer.getComputedTextLength()-17)/2
          asset(assets.mark,'mark',left,height-15.5,13)
          footer.setAttribute('x',left+17)
        }
      }
      for (const name of ['bevel','core']) defs.querySelector('#'+id+name)?.remove()
      const bevel=gradient('bevel',dark?['#686868','#262626']:['#f9f9f9','#979797'])
      const core=gradient('core',dark?['#464646','#373737']:['#e3e3e3','#bfbfbf'])
      layout.screws.forEach(([x,y],i)=>{
        const screw=add(body,'g',{transform:'translate('+x+' '+y+')'})
        disc(screw,6.2,dark?'#121212':'#888',.45)
        disc(screw,5.85,bevel)
        disc(screw,5.15,core)
        add(screw,'path',{d:'M-.62 -3.55H.62L1.03 -1.03 3.55 -.62V.62L1.03 1.03 .62 3.55H-.62L-1.03 1.03 -3.55 .62V-.62L-1.03 -1.03Z',
          fill:dark?'#121212':'#7a7a7a',transform:'rotate('+((angles[i]??i*1.17)*180/Math.PI)+')'})
      })
      for (const p of layout.ports) {
        const port=add(body,'g',{'data-port':p.type+'-'+p.id,transform:'translate('+p.x+' '+p.y+') scale('+p.width/24+')'})
        add(port,'title',{},p.name+' · '+p.type)
        const silver = p.type === 'output' ? !dark : dark
        use(port,silver?'silver':'black',0,0)
      }
    }
    function labels(rows) {
      print.replaceChildren()
      for (const [x,y,size,ink,alpha,text] of rows)
        add(print,'text',{x,y,'font-size':size,opacity:alpha,fill:ink==='output'?(dark?'#252525':'#efefed'):'var(--sc-ink)'},text)
    }
    function encoder(p, {radius=9,track=13,stroke=1.7,sweep=Math.PI*.75,step=0,onChange}={}) {
      const g=add(hardware,'g',{transform:'translate('+p.x+' '+p.y+')','data-param':p.id,role:'slider',
        'aria-label':p.name,'aria-valuemin':p.min,'aria-valuemax':p.max,tabindex:0,style:'touch-action:none;cursor:ns-resize'})
      const tip=add(g,'title')
      disc(g,track+stroke,'transparent')
      const x=track*Math.sin(sweep),y=-track*Math.cos(sweep)
      add(g,'path',{d:'M'+(-x)+' '+y+' A'+track+' '+track+' 0 1 1 '+x+' '+y,fill:'none',stroke:'var(--sc-track)','stroke-width':stroke})
      use(g,'cap',0,0).setAttribute('transform','scale('+radius+')')
      const pointer=add(g,'g',{fill:'#fafaf8'})
      add(pointer,'rect',{x:-Math.min(1,radius*.08),y:-radius*.82,width:Math.min(2,radius*.16),height:radius*.48,rx:radius*.04})
      add(pointer,'circle',{cy:-track,r:Math.min(1.75,radius*.115),stroke:'#121212','stroke-width':Math.min(1.4,radius*.14),'paint-order':'stroke'})
      let value, drag
      const span=p.max-p.min
      function set(v,notify=false) {
        if(step) v=p.min+Math.round((v-p.min)/step)*step
        v=Math.min(p.max,Math.max(p.min,v))
        if (v===value) return
        value=v
        pointer.setAttribute('transform','rotate('+((2*(v-p.min)/span-1)*sweep*180/Math.PI)+')')
        g.setAttribute('aria-valuenow',v)
        tip.textContent=p.name+' · '+Number(v.toFixed(3))
        if(notify) onChange?.(v)
      }
      g.onpointerdown=e=>{
        if(e.button!==0 || !e.isPrimary) return
        g.setPointerCapture(e.pointerId)
        drag={y:e.clientY,value}
      }
      g.onpointermove=e=>{
        if(!drag||!g.hasPointerCapture(e.pointerId))return
        set(drag.value+(drag.y-e.clientY)*span/(e.shiftKey?2200:220),true)
      }
      g.onlostpointercapture=()=>{drag=null}
      g.ondblclick=()=>set(p.default,true)
      g.onkeydown=e=>{
        const delta={ArrowDown:-1,ArrowLeft:-1,ArrowUp:1,ArrowRight:1}[e.key]
        if (!delta && e.key!=='Home') return
        e.preventDefault()
        set(delta?value+delta*(step||span/(e.shiftKey?1000:100)):p.default,true)
      }
      set(p.default)
      return set
    }
    function serialize({fontFace='', notices='', scale=1} = {}) {
      const copy=svg.cloneNode(true)
      copy.setAttribute('width',width*scale)
      copy.setAttribute('height',height*scale)
      copy.removeAttribute('style')
      // Resolve inherited colors before detaching the SVG from its page.
      const palette=getComputedStyle(svg)
      for (const node of copy.querySelectorAll('[fill],[stroke]')) {
        for (const attr of ['fill','stroke']) {
          const value=node.getAttribute(attr)
          if (value?.startsWith('var(')) {
            const color=palette.getPropertyValue(value.slice(4,-1)).trim()
            if (color) node.setAttribute(attr,color)
          }
        }
      }
      for (const control of copy.querySelectorAll('[role=slider]')) {
        control.removeAttribute('tabindex')
        control.removeAttribute('style')
        control.removeAttribute('role')
        for (const attr of ['aria-valuemin','aria-valuemax','aria-valuenow']) control.removeAttribute(attr)
      }
      if (notices) add(copy,'metadata',{},notices)
      if (fontFace) add(copy,'style',{},fontFace)
      return new XMLSerializer().serializeToString(copy)
    }
    theme(dark)
    return {svg,overlay,theme,encoder,labels,serialize}
  }
  return {mount}
})()
