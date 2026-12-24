# Prototype and acceptance

## Running the Windows prototype

Use the in-tree shared kit and a MinGW64 shell from the Video repository.
Set `RACK_DIR` to an absolute Rack SDK 2.6.6 path.

```sh
make -j4 RACK_DIR="$RACK_DIR" all build/vector-probe.dll test-typography
make -C vector test test-mapping
```

In PowerShell run `./tests/vector_rack.ps1 -RackHome 'D:\Program Files\VCV'`.
Add `-Text` to verify the saved Text → Vector Transform → Vector Render → Monitor graph.
Add `-Text -Interactive` to open that same fixture using the regular development DLL.
It creates a separate Rack user directory under build/vector-tests for each invocation.
Only the probe DLL runs diagnostics and closes the test window. The standard plugin.dll
is for interactive use. Keep the probe and all generated fixtures out of distributions.

The test checks the default grid, video alpha versus mask, static frame reuse, offline
links, type mismatch, cycle rejection, reconnection, project dimensions, alternative
layouts, gate release, CV, attribute variation and Monitor framebuffer content.
Raw RGBA captures use a bottom-left origin. The test compares the full video frames
between CV and ATTR. Offline links exercise graph evaluation without encoding a movie.

Run the SVG parser, file loader and mesh regressions with the same SDK:

```sh
make -C video RACK_DIR="$RACK_DIR" test-svg-document test-vector-mesh
make -j4 RACK_DIR="$RACK_DIR" video/build/vector-probe.dll
```

These commands run from the combined repository root. On Windows, run
`video/tests/svg_rack.ps1` in PowerShell to test the combined plugin in a private Rack
profile. The probe checks the actual gradient pixels, VIDEO/MASK/ID/DIST live versus
detached replay, open fills, malformed keyframes, embedded patch data, undoable file
bindings, MORPH CV and both knob regions in both themes. The CPU test reports interpolation
and triangulation time for dense SVGs. A measurement is independent of GPU render time.

Vector Render adapts curve subdivision to projected size. Strictly convex single contours
use a direct triangle fan, while compound and nonconvex fills use libtess2 with their winding rule.
It uses `scv::triangulateStroke` for open and closed strokes
(Butt/Round/Square caps, Miter/Round/Bevel joins). Geometry shared by a glyph has one mesh per
renderer. A larger projected size can replace that mesh with a finer one. Up to 2.1 megapixels
the renderer resolves a 2× supersampled premultiplied canvas with stencil deduplication into
straight RGBA (`VIDEO`) and matching grayscale coverage (`MASK`). Larger targets render at native
resolution. `ID` renders native-resolution object IDs (`(i + 1) / N`, background 0) without
anti-aliasing blur, and `DIST` runs JFA+1 signed distance over `MASK` using the configurable pixel
range.

## Extended vector modules

* **Shape (12 HP):** 10 procedural primitives (`Circle`, `Rectangle`, `Triangle`, `Polygon`, `Star`,
  `Ring`, `Rounded`, `Line`, `Arc`, `Cross`) with `Sides` and `Detail` controls. Open paths (`Line`,
  `Arc`) emit a default stroke so they render immediately without requiring `Vector Style`.
* **SVG (16 HP):** Parses embedded UTF-8 SVG markup via NanoSVG (up to 512 KiB) or five built-in
  emblems into normalized `VEC` scenes with per-shape pivots, fills, strokes, opacity and fill rules.
  Open SVG contours close implicitly for filling and retain open stroke caps. Solid paint, linear
  gradients and centered radial gradients carry RGB and alpha through VEC, including repeat and reflect
  spread methods. Colors White preserves opacity and paint alpha. Combined uses one common style and
  fill rule. Per Shape preserves the individual paint and pivot. NanoSVG's SVG subset and centered
  radial gradient model still apply; SVG filters, text and raster elements require conversion first.
  Morph accepts one target or a filename-ordered directory of 2-32 SVG keyframes (512 KiB per file,
  4 MiB total, one million parsed path points across the sequence). Each keyframe requires the same
  canvas dimensions, original shape and contour order, matching segment counts, fill rules and winding,
  including when Combined flattens the shapes into one row. Align corresponding start points before
  loading. Shared normalization bounds prevent per-keyframe recentering. CV Morph spans 0-100% over
  equally spaced keyframes, interpolating control points, pivots, colors and gradient stops. Gradient
  type and spread switch at the midpoint if they differ. Invalid targets preserve the independently
  parsed static source and report a status error. File bindings are session-local and undoable;
  Reload reads both individually loaded files or the active folder. Patch files carry embedded markup.
* **Vector Merge (12 HP):** Combines up to four `VEC` inputs in painter's order (`A → D` or `D → A`)
  with per-layer toggles, CV gates and a normalized `layer` attribute.
* **Vector Select (12 HP):** Computes per-object `selection` weights (`Range`, `Step`, `Random`,
  `Wave`, `Radial`, `Mask` via video luminance probe, `Uniform`) with `Replace`/`Multiply`/`Add`/
  `Max`/`Subtract` combine modes and `Invert`.
* **Vector Style (12 HP):** Per-object HSL Fill, Opacity and Stroke (`Fill`, `Outline`, `Stroke`,
  `Both`, plus Cap/Join pickers) with the shared CV / ATTR knob layer and `Mix` blending.

## Text, 24 HP

The module stores UTF-8, grouping, anchor, reveal mode and axis tags in Rack history.
Rack parameters carry the eight continuous values and their CV influences. The audio
callback only samples voltages. The catalog scans installed, project and user-selected
font files on a worker. A local preferences file stores selected paths and favorites.
The patch references a face by file fingerprint and collection index. A fallback leaves
the requested ID intact. The browser previews only the visible page.

SheenBidi orders runs, HarfBuzz shapes each script span and supplies the outlines.
A row represents a cluster, whitespace-delimited word, explicit line or whole block.
Each part references one outline with a local placement, glyph ID and UTF-8 byte offset.
The immutable text source carries the original bytes, resolved face ID and variations.
Array shares parts across instances. Transform sees a single pivot per row. Reveal uses
logical cluster order and preserves row identity. Reflow realigns the surviving advances.
The current implementation uses one outline face per module and supports explicit
line breaks. It does not automatically wrap paragraphs or composite color bitmap glyphs.

## Acceptance sequence

1. Shape emits a unit circle. Array creates an 8 × 8 grid sharing one geometry.
2. Vector Transform maps Index to Shift Y and Random to Rotate. Use a noncircular shape too, so rotation
   is observable. Split the input to a second renderer to check branch isolation.
3. Vector Render feeds Monitor. Compare live and offline at fixed frames. Test unplug, reconnect,
   reset, duplication, project reload, undo and redo.
4. Substitute Text. Verify that transforms consume the same scene contract without glyph-specific code.

## Vector Transform, 12 HP

Keep the Signal Cult Video header and footer. Place the CV / ◆ ATTR switch above six fixed rows.
Each row has a left CV input, the combined knob and a two-line label. Bottom left holds VEC input
and reset. Put VEC output on the contrasting right surface. VEC connections use the turquoise
signal color from Rack palette slot 9 with a narrower near-black spiral and a narrow–wide–narrow
sleeve pattern at both ends. The stored Rack cable colors remain available when digital markings are disabled.

| Parameter | Example source | Amount |
| --- | --- | --- |
| Shift X | None | 0% |
| Shift Y | Index | +45% |
| Rotate | Random | −64% |
| Scale X | Word | +25% |
| Scale Y | Index | +60% |
| Skew | None | 0% |

Use red CV spans and a live dot only with CV connected. Show a diamond for assigned sources.
ATTR exposes a pink span, source picker and signed amount. The center always edits Base.
Verify both hit regions in Rack in Light and Dark with CV connected and disconnected. Switching
layers must leave all three parameter values and rendered pixels unchanged. Check the hidden
ring remains automatable and missing sources restore without changing the saved mapping.
