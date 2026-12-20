// Runs in the manual's browser context. Check layout after images have decoded.
module.exports = async function checkContent() {
  const root = document.querySelector('article')
  const problems = []
  const images = [...root.querySelectorAll('img')]
  const downloads = [...root.querySelectorAll('a[download]')]
  const pages = new Set()
  for (const page of window.SCManual.getState().pages) {
    pages.add(page.id)
    if (page.body && typeof page.body === 'object') {
      for (const lang of Object.keys(page.body)) pages.add(page.id + '-' + lang)
    }
  }
  const ids = new Set()
  for (const el of document.querySelectorAll('[id]')) {
    if (ids.has(el.id)) problems.push('Duplicate ID: ' + el.id)
    ids.add(el.id)
  }
  const describe = el => (el.alt || el.title || el.getAttribute('aria-label') ||
    el.getAttribute('download') || el.textContent.trim() || el.parentElement.className || el.tagName).slice(0, 85)

  await Promise.all(images.map(async img => {
    img.loading = 'eager'
    try {
      await img.decode()
    } catch {
      problems.push('Cannot decode image: ' + describe(img))
    }
  }))
  await document.fonts.ready
  const files = []
  for (const el of [...images, ...root.querySelectorAll('video')]) {
    // Inactive alternatives and collapsed disclosure content have no layout box.
    if (!el.getClientRects().length) continue
    if (el.matches('video') && !el.readyState && el.preload === 'none') continue
    const box = el.getBoundingClientRect()
    let {left, top, right, bottom} = box
    if (el.matches('[data-fill-crop]') || (el.matches('.figure > img') && window.SCManual.getState().active.crop)) {
      const frame = el.parentElement.getBoundingClientRect()
      if (left > frame.left + 1 || top > frame.top + 1 ||
          right < frame.right - 1 || bottom < frame.bottom - 1) {
        problems.push('Incomplete crop: ' + describe(el))
      }
    }
    for (let ancestor = el.parentElement; ancestor; ancestor = ancestor.parentElement) {
      const css = getComputedStyle(ancestor)
      // Scrollable content can be brought into view, hidden overflow cannot.
      const bounds = ancestor.getBoundingClientRect()
      if (['hidden', 'clip'].includes(css.overflowX)) {
        left = Math.max(left, bounds.left)
        right = Math.min(right, bounds.right)
      }
      if (['hidden', 'clip'].includes(css.overflowY)) {
        top = Math.max(top, bounds.top)
        bottom = Math.min(bottom, bounds.bottom)
      }
    }
    if (right <= left || bottom <= top) problems.push('Empty or clipped media: ' + describe(el))
  }
  for (const link of root.querySelectorAll('a[href^="#"]')) {
    if (!link.hash) continue
    const id = link.hash.slice(1).split('/')[0]
    if (!pages.has(id) && !document.getElementById(id)) problems.push('Unknown chapter: ' + link.hash)
  }
  for (const link of downloads) {
    const href = link.getAttribute('href')
    if (!href || href === '#' || (href.startsWith('data:') && !/^[^,]+,./.test(href))) {
      problems.push('Missing download: ' + describe(link))
    } else if (link.protocol === 'file:' || link.origin === location.origin && /^https?:$/.test(link.protocol)) {
      files.push(link.href)
    }
  }
  if (document.documentElement.scrollWidth > innerWidth + 1) problems.push('Horizontal overflow after loading media')
  return {files, problems:[...new Set(problems)]}
}
