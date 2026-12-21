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
