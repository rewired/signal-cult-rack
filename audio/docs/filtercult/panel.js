const filterLayout = @@PANEL_LAYOUT@@
const filterPrint = @@PANEL_PRINT@@

function filterPanel(onType) {
  const panel = SCPanel.mount(document.getElementById('filter-panel'), filterLayout)
  const output = document.getElementById('panel-value')
  const theme = document.getElementById('panel-theme')
  let dark = true, current = 7
  const screen = document.getElementById('response')
  screen.setAttribute('x',182)
  screen.setAttribute('y',95)
  screen.setAttribute('width',262)
  screen.setAttribute('height',201)
  screen.setAttribute('preserveAspectRatio','none')
  panel.overlay.append(screen)
  const display = document.createElementNS(panel.svg.namespaceURI,'text')
  display.setAttribute('font-family','monospace')
  display.setAttribute('font-size',12)
  display.setAttribute('fill','#20e6c1')
  display.setAttribute('x',190)
  display.setAttribute('y',72)
  panel.overlay.append(display)
  const setters = []
  for (const knob of filterLayout.knobs) {
    setters[knob.id] = panel.encoder(knob, {
      radius:knob.radius, track:knob.track, stroke:2,
      onChange(value) {
        output.textContent=knob.name+' · '+Math.round(value*100)+'%'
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

      panel.labels(filterPrint[mode])
      display.textContent = String(mode+1).padStart(2,'0')+' / '+filterPrint.length+'   '+title
      output.textContent = 'TYPE · '+(mode+1)
    }
  }
}
