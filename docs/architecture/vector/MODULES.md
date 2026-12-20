# Prototype and acceptance

## Running the Windows prototype

The development branch currently needs the sibling shared kit checkout on
`feature/attribute-mapping`. Use a MinGW64 shell from the Video repository. Set
`RACK_DIR` to an absolute Rack SDK 2.6.6 path.

```sh
make -j4 RACK_DIR="$RACK_DIR" SC_KIT_DIR=../signal-cult-vcv/kit all build/vector-probe.dll
make -C vector test test-mapping SC_KIT_DIR=../../signal-cult-vcv/kit
```

In PowerShell run `./tests/vector_rack.ps1 -RackHome 'D:\Program Files\VCV'`.
It creates a separate Rack user directory under build/vector-tests for each invocation.
Only the probe DLL runs diagnostics and closes the test window. The standard plugin.dll
is for interactive use. Keep the probe and all generated fixtures out of distributions.

The test checks the default grid, video alpha versus mask, static frame reuse, offline
links, type mismatch, cycle rejection, reconnection, project dimensions, alternative
layouts, gate release, CV, attribute variation and Monitor framebuffer content.
Raw RGBA captures use a bottom-left origin. The test compares the full video frames
between CV and ATTR. Offline links exercise graph evaluation without encoding a movie.

The current renderer accepts the convex contours from Shape. It flattens cubic arcs to
24 segments per quadrant, draws triangle fans and resolves a 2× supersampled canvas
up to 2.1 megapixels. Larger targets render at native resolution. Overlap forms a union
with one uniform RGBA fill. Holes, arbitrary concave outlines and DIST require a later pass.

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
and reset. Put VEC output on the contrasting right surface. Keep existing cable colors unchanged
until the VEC cable convention is agreed.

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
