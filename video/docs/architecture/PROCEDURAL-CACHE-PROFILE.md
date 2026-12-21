# Noise and Raster Rupture procedural work

Baseline `0ff641f`. Tests ran in an isolated Windows Rack host on a GeForce RTX 2070, OpenGL 4.6, driver 610.88. The build omitted 3D. No render backend, graph, public parameters, patch format or history semantics changed.

## Measurements

| GPU interval in ms | Live before | Live after | UHD before | UHD after |
| --- | ---: | ---: | ---: | ---: |
| Voronoi | 0.861 | 0.488 | 4.592 | 1.892 |
| Voronoi Edges | 0.870 | 0.499 | 4.634 | 1.920 |
| Noise including seed draws | 1.732 | 0.988 | 9.226 | 3.812 |
| Signal Cult - Feedback graph | 3.187 | 2.433 | 16.318 | 9.362 |
| Surface, warm | 0.783 | 0.432 | 4.214 | 1.696 |
| Effect | 2.882 | 2.886 | 14.564 | 10.773 |
| Display | 0.074 | 0.074 | 0.320 | 0.272 |
| History | 0.053 | 0.053 | 0.266 | 0.197 |
| Rupture Lab graph | 4.089 | 3.744 | 20.798 | 14.023 |

Each live value is the median of three run medians at 1920 × 1080 in A B B A A B order, with A as the baseline. Each run requests all monitors for 60 frames and discards the first 12 for timing. The 3840 × 2160 replay values come from one 16-frame take per version after four warm-up frames. Graph timing in replay covers the root request before packing and encoding. The two examples have different workloads. The Noise total sums both cellular passes and any grid draws within each frame before taking medians. Rebuilds can have a zero median because most frames hit the cache.

In the comparison runs the two Noise generators issued 18 grid draws over 60 live frames and 5 over 16 replay frames. The median cost per grid draw was 0.010 ms live and 0.009 ms in replay. Rupture Lab built its reusable fields once per run. That draw took 0.508 ms live and 1.464 ms in replay, during warm-up.

GPU clocks varied. The live repeats give a better indication of sustained improvement than a single UHD run. The results describe these examples on this machine. Changes in unaffected passes can also move the total.

## Noise

Voronoi and Voronoi Edges use one 192 × 64 RGBA32F texture per active generator (192 KiB). It stores three 64 × 64 grids of hash pairs at consecutive integer times. Both output ports can reuse these hashes. The fractional interpolation and nearest-distance search run in the original order at pixel resolution. The key contains the integer scroll origin, seed and time slice. A change to the fractional phase alone does not require a separate grid draw unless it crosses a time boundary.

All nine neighbors must be inside the grid. Outside it the original hash calculation runs directly. Connected modulation fields, the reference path, older GL contexts and unavailable grid storage also use direct calculation. Other Noise algorithms do not allocate this texture. The `gl.VoronoiSeeds` stage records grid generation separately.

## Raster Rupture

The surface pass stores the raw clump and horizontal cut fields in an RG32F texture after the surface orientation and random seed repeat. The texture must also match the current dimensions. At 1920 × 1080 it costs 15.82 MiB per active instance, at 3840 × 2160 it costs 63.28 MiB. The profiler records construction under `paper`. The first frame uses direct evaluation. Changes to source, masks, damage, ink or feedback are still applied every frame.

Caching the weighted paper sum changed pixels in the thresholded output, including with 32-bit floating-point storage. That experiment was discarded. The final shader keeps the weighted sum in its original expression. Changes in seed and direction invalidate the two reusable fields. The original calculation remains available when the cache is absent.

## Verification

- Signal Cult - Feedback and Rupture Lab matched the baseline in all first 12 live frames per monitor at 1080p and all 16 UHD frames per take. Comparisons used exact unsigned 16-bit RGBA readbacks without encoding.
- Two additional 20-frame Noise fixtures compared both outlets against direct GL rendering and panel-free replay. They covered switching modes, seeds, tiling, high frequencies, negative scroll, phase and domain warp, plus connected field modulation.
- A 16-frame Raster Rupture fixture compared cached and direct surface evaluation while changing angle, seed, route rotation and damage. An additional 32-frame sequence exercised all five styles, mask and source views on both implementations.
- Feedback regression sequences passed with 600 Color Source frames and 240 Pattern frames, two consumers, reset, bypass and two replays per sequence.

Readbacks compare the rendered textures before encoding. The tests do not establish parity on other GPUs or under forced allocation failure.
