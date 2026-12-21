const get = selector => document.querySelector(selector)
const dialog = get('dialog')
const video = get('video')
const patches = document.querySelectorAll('.patch')
const tracks = [
  ['silence', 'A glowing fractal cube rendered inside VCV Rack'],
  ['vespers', 'Magenta waves folding into a spiral'],
  ['druckkammer', 'A red mushroom surrounded by geometric outlines']
]
const still = get('#still')
// Native lazy loading can run before the tour has its final scroll height.
function loadStill() {
  const base = 'assets/' + tracks[current][0]
  still.srcset = current === 0 ? still.dataset.srcset :
    base + '.webp 360w, ' + base + '-720.webp 720w, ' + base + '-1080.webp 1080w'
  still.src = current === 0 ? still.dataset.src : base + '-1080.webp'
  still.alt = tracks[current][1]
}
let current = 0

function selectTrack(step) {
  current = (current + step + tracks.length) % tracks.length
  const patch = patches[current]
  const title = patch.querySelector('h3').textContent
  get('#lesson').href = patch.querySelector('.tutorial').href
  get('#full').href = get('#watch').href = patch.querySelector('.youtube').href
  if (step) loadStill()
  get('#counter').textContent = '0' + (current + 1) + ' / 03 · 18s preview · Flashing images'
  get('#track').textContent = title
  get('.play').setAttribute('aria-label', 'Preview ' + title)
}

function loadImage(image) {
  if (image.hasAttribute('src')) return
  if (image === still) return loadStill()
  if (image.dataset.srcset) image.srcset = image.dataset.srcset
  image.src = image.dataset.src
}
const deferredImages = document.querySelectorAll('img[data-src]')
if ('IntersectionObserver' in window) {
  const observer = new IntersectionObserver(entries => {
    for (const entry of entries) {
      if (!entry.isIntersecting) continue
      observer.unobserve(entry.target)
      loadImage(entry.target)
    }
  }, {rootMargin: '600px 0px'})
  deferredImages.forEach(image => observer.observe(image))
} else {
  deferredImages.forEach(loadImage)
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
