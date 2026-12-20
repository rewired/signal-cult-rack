# Rendering

Vector Render is the explicit raster boundary. Start with orthographic instanced circles. Target the
current project dimensions, retain alpha and follow the existing Video color and compositing conventions.
Cache geometry independently of transforms. Adapt curve subdivision to projected size. Test contour holes,
overlap, transparency and narrow strokes. Render only requested passes.

Derive MASK from visible coverage. The first DIST pass may reuse the raster distance transform.
Document its resolution dependence. Keep exact geometric distances separate. ID represents the visible
object, with background reserved and a documented lookup before exposing it as a numeric pass.

Text adapters discover system faces, shape Unicode runs and cache outlines by face identity, glyph and
variation axes. Preserve the requested face on fallback. Do not copy installed fonts automatically.
Validate deterministic replay with identical font files. Test missing fonts, ligatures and combining marks.
Keep graphics calls on the context owner and release cached resources on context replacement.
