# Paired UHD consumer checks

A is `6614b76` and B is `3ed73c0`. The [previous profile](UHD-GRAYSCALE-PROFILE.md) compared separate runs. Its 9.9% gap against the parent motivated this paired test.

The paired runs do not reproduce the earlier slowdown. The mean UHD difference was −0.18%, smaller than the change associated with rendering order. Tidal Memory accounts for most of the difference and its paired median change was only −0.014 ms. The two versions were effectively tied in the first session. These results do not establish an overall speedup.

Live validation has a small CPU cost. With four Time Field readers the warm CPU loop took 3.66 µs more per outlet while the GPU interval fell by 100 µs. Both render orders favored B for Time Field. Grade showed no consistent timing advantage across orders. These metrics describe different timelines. Keep the validation in place and revisit it if profiling a larger live graph shows substantial lookup time.

## Controls

- Windows, GeForce RTX 2070, OpenGL 4.6, driver 610.88. Both builds run in the same Rack test process and OpenGL context with separate model registries, graph state and targets. The test host uses the registered model for Rack’s identity check during JSON loading and restores B’s model before graph evaluation. External Raster Rupture shaders match both revisions. Mesh registration and evaluation are excluded.
- Each workload uses two fresh host sessions. Each session has two rounds with independent state. Order switches every frame and reverses in round two. Each measured frame runs twice in each order overall. GPU timestamp queries are resolved before switching renderers. Clocks were not locked.
- Replay uses the same 20 numbered takes at 24 fps. Frames 0–3 warm up each round. Frames 4–15 yield 48 pairs per patch. Raster Loop stays at 64 × 36, outside the 912 UHD pairs. Take checksums and output sizes are verified. The test stops at the graph output because simultaneous FFV1 startup failed in the harness. No encoder, output packing or file readback is timed. Compare versions within this test. Absolute times are sensitive to scheduling.
- Live graphs use real Rack panels and cables. Pattern feeds one red Channel Split outlet shared by one or four Grade or Time Field modules. Each frame pulls all sinks. Frames 8–31 yield 96 pairs per configuration. GPU time sums the sink root intervals. The test checks the actual compact flag. It excludes panel drawing and is not a real-time FPS test.
- The instrumented method counts calls and acceptances. After timing, a separate CPU loop repeats each final-frame query against the same warmed routing graph. Each round discards one batch, then uses 10 batches of 4,096 calls for replay or 20 batches of 8,192 calls for live. Tables show the median of round medians, summed over distinct calls per frame. These are warm CPU estimates. They exclude topology changes and must not be added to GPU intervals.

## Replay graph timing

All changes are B minus A. The order columns separate pairs in which A or B rendered first.

| Scope | Pairs | A ms | B ms | Change ms | Change % | A first Δ ms | B first Δ ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| All UHD | 912 | 3.428867 | 3.422617 | -0.006250 | -0.182 | +0.012016 | -0.024516 |
| Session 1 | 456 | 3.431523 | 3.431732 | +0.000209 | +0.006 | +0.010981 | -0.010562 |
| Session 2 | 456 | 3.426211 | 3.413502 | -0.012710 | -0.371 | +0.013050 | -0.038470 |
| No checks | 864 | 3.214555 | 3.213867 | -0.000688 | -0.021 | +0.005157 | -0.006534 |
| Tidal Memory | 48 | 7.286481 | 7.180114 | -0.106367 | -1.460 | +0.135461 | -0.348196 |
| Raster Loop (native) | 48 | 0.046703 | 0.046136 | -0.000567 | -1.213 | +0.000280 | -0.001413 |

Only Tidal Memory calls the check at UHD. All three checks succeed in both builds. Together they cost approximately 0.086 µs in A and 0.079 µs in B per frame in the CPU loop. Raster Loop also makes three successful calls. The other 18 UHD patches make zero calls.

## Live sampling and CPU cost

| Consumers | Storage A → B | CPU A µs | CPU B µs | GPU A ms | GPU B ms | GPU change % | A first Δ ms | B first Δ ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Grade x1 | R16 → R16 | 0.884 | 0.996 | 0.9785 | 0.9790 | +0.06 | +0.0266 | -0.0255 |
| Grade x4 | R16 → R16 | 3.557 | 3.890 | 2.9521 | 2.9438 | -0.28 | +0.0231 | -0.0396 |
| TimeField x1 | RGBA16 → R16 | 0.965 | 1.073 | 1.0176 | 0.9452 | -7.12 | -0.0714 | -0.0734 |
| TimeField x4 | RGBA16 → R16 | 1.096 | 4.755 | 3.3154 | 3.2152 | -3.02 | -0.0992 | -0.1011 |

Grade is the control. Both versions already sample the shared compact texture. With Time Field, A rejects the first destination and stops. B validates every reader once per shared outlet per frame. The extra CPU work allows one UHD R16 target instead of RGBA16, saving 47.461 MiB even with four sinks.

## Per-patch GPU results

| Patch | A ms | B ms | Mean Δ ms | Median paired Δ ms | Checks per frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| Blend Plus | 3.0788 | 3.0742 | -0.00457 | -0.00352 | 0 |
| Broken FM | 2.9672 | 2.9676 | +0.00042 | -0.00090 | 0 |
| Bucket Rot | 0.7016 | 0.7025 | +0.00088 | -0.00011 | 0 |
| Cellular Current | 2.0106 | 2.0097 | -0.00097 | -0.00042 | 0 |
| Color Mask | 1.9270 | 1.9249 | -0.00207 | -0.00296 | 0 |
| CRT SIM | 2.6322 | 2.6274 | -0.00482 | +0.00222 | 0 |
| Folded Coordinates | 0.7644 | 0.7645 | +0.00006 | +0.00000 | 0 |
| Format Master | 1.8299 | 1.8298 | -0.00011 | +0.00030 | 0 |
| Grid Rot | 0.8455 | 0.8425 | -0.00304 | +0.00000 | 0 |
| HSV Oscillator | 2.9291 | 2.9227 | -0.00640 | -0.00530 | 0 |
| Molten Tide | 4.4096 | 4.4067 | -0.00284 | -0.00246 | 0 |
| Pixelate | 0.3887 | 0.3887 | -0.00002 | +0.00000 | 0 |
| Procedural Geometry | 1.9268 | 1.9265 | -0.00026 | -0.00022 | 0 |
| Quarter Turn | 2.8919 | 2.8918 | -0.00007 | +0.00002 | 0 |
| Raster Loop | 0.0467 | 0.0461 | -0.00057 | +0.00000 | 3 |
| Rings | 1.2961 | 1.2972 | +0.00116 | +0.00053 | 0 |
| Rupture Lab | 13.9707 | 13.9810 | +0.01032 | -0.00691 | 0 |
| SDF Boolean | 3.8169 | 3.8189 | +0.00200 | +0.00283 | 0 |
| Signal Cult - Feedback | 9.4751 | 9.4731 | -0.00206 | +0.00254 | 0 |
| Tidal Memory | 7.2865 | 7.1801 | -0.10637 | -0.01386 | 3 |
