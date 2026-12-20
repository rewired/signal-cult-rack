// Playwright serializes this function into the browser. A page can fit its
// viewport while a single flex child collapses to the width of a badge.
module.exports = async function checkLayout() {
  const root = document.querySelector('article')
  await document.fonts.ready
  // Let responsive layout and marker ResizeObservers settle after a resize.
  await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)))
  const issues = new Set()
  const range = document.createRange()
  const controls = 'button,label,input,select,textarea,output,a,summary'
  const boxes = []
  const cache = new Map()
  function style(el) {
    if (!cache.has(el)) cache.set(el, getComputedStyle(el))
    return cache.get(el)
  }
  function report(type, el, text) {
    const name = el.id ? '#'+el.id : el.localName + (el.classList.length ? '.'+el.classList[0] : '')
    issues.add(type+' '+name+' '+text.trim().replace(/\s+/g,' ').slice(0,65))
  }
  function visible(el) {
    if (!el.checkVisibility({opacityProperty:true, visibilityProperty:true})) return false
    for (let p = el; p && p !== root; p = p.parentElement) {
      if (p.parentElement?.matches('details:not([open])') && p.localName !== 'summary') return false
    }
    return true
  }
  // Compare only visible portions of scrollable panels with other controls.
  // Hidden overflow, in contrast, makes clipped text unreachable.
  function measure(el, rect, text, control) {
    let {left, top, right, bottom} = rect
    for (let p = el; p && p !== document.body; p = p.parentElement) {
      const css = style(p)
      if (css.overflowX === 'visible' && css.overflowY === 'visible') continue
      const b = p.getBoundingClientRect()
      if (['hidden','clip'].includes(css.overflowX) && (left < b.left-2 || right > b.right+2) ||
          ['hidden','clip'].includes(css.overflowY) && (top < b.top-2 || bottom > b.bottom+2)) {
        report('Clipped content', el, text)
      }
      if (css.overflowX !== 'visible') {
        left = Math.max(left, b.left)
        right = Math.min(right, b.right)
      }
      if (css.overflowY !== 'visible') {
        top = Math.max(top, b.top)
        bottom = Math.min(bottom, b.bottom)
      }
      if (left >= right || top >= bottom) return
    }
    if (control) boxes.push({left, top, right, bottom, el, text, control})
  }
  const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT)
  for (let node; (node = walker.nextNode());) {
    const el = node.parentElement
    const text = node.data
    if (!text.trim() || el.closest('script,style,svg,option,textarea,template') || !visible(el)) continue
    range.selectNodeContents(node)
    const rects = [...range.getClientRects()].filter(r => r.width > 1 && r.height > 1)
    if (!rects.length) continue
    const control = el.closest(controls)
    // Allow ordinary wrapping between words, long URLs and source listings.
    if (rects.length > 1 && !el.closest('pre,code') && style(el).writingMode === 'horizontal-tb') {
      for (const word of text.matchAll(/[\p{Script=Latin}\d]+/gu)) {
        if (word[0].length < 3 || word[0].length > 12) continue
        range.setStart(node, word.index)
        range.setEnd(node, word.index + word[0].length)
        const lines = [...range.getClientRects()].filter(r => r.width > 0)
        if (lines.some(r => r.top >= lines[0].bottom-2)) {
          report('Split word '+word[0], el, text)
          break
        }
      }
    }
    for (const rect of rects) measure(el, rect, text, control)
  }
  for (const el of root.querySelectorAll('input,select,textarea')) {
    if (visible(el)) measure(el, el.getBoundingClientRect(), el.id || el.name || el.type, el)
  }
  boxes.sort((a,b) => a.top-b.top)
  for (let i=0; i<boxes.length; i++) {
    const a = boxes[i]
    for (let j=i+1; j<boxes.length && boxes[j].top<a.bottom-2; j++) {
      const b = boxes[j]
      if (a.control === b.control) continue
      if (Math.min(a.right,b.right)-Math.max(a.left,b.left) > 2)
        report('Control overlap', a.el, a.text.trim()+' / '+b.text.trim())
    }
  }
  if (document.documentElement.scrollWidth > innerWidth+1) issues.add('Horizontal page overflow')
  return [...issues]
}
