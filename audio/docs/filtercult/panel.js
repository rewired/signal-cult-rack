const filterLayout = @@PANEL_LAYOUT@@
const filterPrint = @@PANEL_PRINT@@

function filterPanel(onType) {
  const panel = SCPanel.mount(document.getElementById('filter-panel'), filterLayout)
  const output = document.getElementById('panel-value')
  const theme = document.getElementById('panel-theme')
  let dark = true, current = 7
  const screen = document.getElementById('response')
  screen.setAttribute('x',10)
  screen.setAttribute('y',84)
  screen.setAttribute('width',430)
  screen.setAttribute('height',158)
  panel.overlay.append(screen)
  const display = document.createElementNS(panel.svg.namespaceURI,'text')
  display.setAttribute('font-family','monospace')
  display.setAttribute('font-size',12)
  display.setAttribute('fill','#20e6c1')
  display.setAttribute('x',24)
  display.setAttribute('y',71)
  panel.overlay.append(display)
  const setters = []
  for (const knob of filterLayout.knobs) {
    setters[knob.id] = panel.encoder(knob, {
      radius:13, track:18, stroke:3.3, sweep:2.55, step:knob.id===0?1:0,
      onChange(value) {
        if (knob.id===0) onType(value)
        else output.textContent=knob.name+' · '+Math.round(value*100)+'%'
      }
    })
  }
  theme.onclick = () => {
    dark = !dark
    panel.theme(dark)
    panel.labels(filterPrint[current])
    theme.textContent = dark ? 'Light panel' : 'Dark panel'
  }
  return {
    serialize: panel.serialize,
    select(mode,title) {
      current = mode
      setters[0](mode)
      panel.labels(filterPrint[mode])
      display.textContent = String(mode+1).padStart(2,'0')+' / '+filterPrint.length+'   '+title
      output.textContent = 'TYPE · '+(mode+1)
    }
  }
}
