# Rendering

Vector Render is the explicit raster boundary. Target the current project dimensions, retain straight
alpha and follow the existing Video color and compositing conventions. Cache fill and stroke meshes
independently of transforms and adapt curve subdivision to projected size. Composite per-object fills
and strokes in premultiplied alpha on a 2× supersampled canvas (up to 2.1 MP) with stencil
deduplication so translucent strokes and fills never double-blend at joins, then unpremultiply on
resolve. Render only requested passes.

Derive MASK from visible coverage (matching VIDEO alpha bit-for-bit). DIST reuses the raster JFA+1
distance transform over MASK with a configurable pixel range (resolution-dependent, centered at 50%).
ID renders at native resolution without anti-aliasing blur so every visible pixel encodes exact object
order (i + 1) / N with 0 strictly reserved for background.

Text adapters discover system faces, shape Unicode runs and cache outlines by face identity, glyph and
variation axes. Preserve the requested face on fallback. Do not copy installed fonts automatically.
Validate deterministic replay with identical font files. Test missing fonts, ligatures and combining marks.
Keep graphics calls on the context owner and release cached resources on context replacement.
