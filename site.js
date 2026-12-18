const get = selector => document.querySelector(selector)
const dialog = get('dialog')
const video = get('video')
const patches = document.querySelectorAll('.patch')
const tracks = [
  ['silence', 'A glowing fractal cube rendered inside VCV Rack'],
  ['vespers', 'Magenta waves folding into a spiral'],
  ['druckkammer', 'A red mushroom surrounded by geometric outlines']
]
let current = 0

function selectTrack(step) {
  current = (current + step + tracks.length) % tracks.length
  const [file, alt] = tracks[current]
  const patch = patches[current]
  const title = patch.querySelector('h3').textContent
  get('#lesson').href = patch.querySelector('.tutorial').href
  get('#full').href = get('#watch').href = patch.querySelector('.youtube').href
  get('#still').src = 'assets/' + file + '.webp'
  get('#still').alt = alt
  get('#counter').textContent = '0' + (current + 1) + ' / 03 · 18s preview · Flashing images'
  get('#track').textContent = title
  get('.play').setAttribute('aria-label', 'Preview ' + title)
}

selectTrack(0)
get('.prev').onclick = () => selectTrack(-1)
get('.next').onclick = () => selectTrack(1)
get('.play').onclick = () => {
  get('#film').textContent = get('#track').textContent
  video.src = 'assets/' + tracks[current][0] + '.mp4'
  video.preload = 'metadata'
  dialog.showModal()
  video.play().catch(() => { /* Native controls remain available. */ })
}
get('#watch').onclick = () => video.pause()
get('dialog button').onclick = () => dialog.close()
dialog.onclose = () => {
  video.pause()
  video.removeAttribute('src')
  video.load()
}

// Draw the three product illustrations in the same coordinate system.
function plot(selector, count, point) {
  const svg = get(selector + ' svg')
  for (let i = 0; i < count; i++) {
    const curve = document.createElementNS(svg.namespaceURI, 'polyline')
    const points = []
    for (let j = 0; j <= 160; j++) {
      const [x,y] = point(j / 160, i / (count - 1))
      points.push(x.toFixed(1) + ',' + y.toFixed(1))
    }
    curve.setAttribute('points', points.join(' '))
    curve.setAttribute('opacity', .35 + .65 * i / count)
    svg.appendChild(curve)
  }
}
const {sin, cos, PI} = Math
plot('.audio', 32, (t,k) => [
  150 + 275*t, 92 + (k-.5)*53 + sin(t*10 - k*3)*sin(t*3)*70
])
plot('.video', 30, (t,k) => {
  const angle = k * 1.65 - .8
  const size = 14 + 91*k
  const x = size * cos(2*PI*t) / Math.max(Math.abs(cos(2*PI*t)),Math.abs(sin(2*PI*t)))
  const y = size * sin(2*PI*t) / Math.max(Math.abs(cos(2*PI*t)),Math.abs(sin(2*PI*t)))
  return [299 + x*cos(angle) - y*sin(angle), 87 + x*sin(angle) + y*cos(angle)]
})
plot('.link', 25, (t,k) => [
  297 + 107*sin(t*2*PI + k*.7), 90 + 63*sin(t*4*PI + k*.45) - 25*sin(t*2*PI)
])
