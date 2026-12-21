# UHD replay after the Video pass optimizations

The 20 example takes passed on a GeForce RTX 2070, OpenGL 4.6, driver 610.88. Nineteen produce 3840 × 2160 images. Raster Loop has a fixed 64 × 36 output. It is included separately and excluded from every aggregate. No 3D workloads were used.

## Method

- **Archive** uses the original [Phase 4 GPU traces](RENDER-CHAIN-PROFILE.md) and the earlier 16-frame offline target counters. The two measurements came from separate runs. The original memory run could not export Raster Loop at UHD.
- **Control** reruns the Phase 4 source at `0a2bc86` with target counters. **Current** uses `8a1ff95` with a test-only MEMORY record after each frame. Both runs use the same numbered takes, an isolated Rack host and the matching Raster Rupture shaders. Current includes the intervening pass optimizations and additional profiling hooks. Neither comparison isolates the cost of the budget check.
- Each take runs for 16 frames at 24 fps with 10-bit FFV1. GPU times average frames 4–15. The graph interval covers the root request before packing and encoding. Module self time subtracts immediate child requests and sums instances and outlets by module type. Synchronization and CPU stalls within these intervals can affect timestamps.
- Memory is the maximum sampled target payload (`stats.bytes`) across all 16 frame ends in MiB. The optional cache column is included in current targets. This excludes driver overhead, encoder storage, other untracked allocations and transient peaks between samples. These are separate patches, so their memory values should not be added to estimate VRAM requirements.

## UHD summary

| Metric | Archive | Control | Current |
| --- | ---: | ---: | ---: |
| Mean graph ms across patches | 6.869 | 6.981 | 4.018 |
| Median of patch means in ms | 4.459 | 4.779 | 3.216 |
| Mean target MiB | 401.34 | 401.34 | 404.69 |
| Largest target footprint in MiB | 998.29 | 998.29 | 998.29 |

## Per-patch results

Time columns follow archive / control / current order. The self-time column tracks the module with the largest current cost across all three runs. Memory columns compare the control and current builds.

| Patch | Graph ms | Module | Self ms | Targets MiB | Cache MiB |
| --- | ---: | --- | ---: | ---: | ---: |
| Rupture Lab | 18.289 / 19.931 / 13.939 | RasterRupture | 15.992 / 17.425 / 12.864 | 680.273 / 743.555 | 63.281 |
| Signal Cult - Feedback | 15.823 / 15.911 / 10.648 | Noise | 7.027 / 7.053 / 4.387 | 553.711 / 554.086 | 0.375 |
| Tidal Memory | 21.885 / 18.191 / 10.144 | Islands | 16.839 / 12.716 / 5.674 | 998.290 / 998.290 | 0.000 |
| Molten Tide | 6.576 / 6.766 / 5.719 | Noise | 2.224 / 2.292 / 2.061 | 490.875 / 490.875 | 0.000 |
| SDF Boolean | 7.700 / 7.139 / 3.963 | DistanceField | 4.810 / 4.379 / 2.112 | 301.591 / 301.591 | 0.000 |
| Quarter Turn | 5.082 / 5.744 / 3.880 | Noise | 2.024 / 2.297 / 2.065 | 490.430 / 490.430 | 0.000 |
| CRT SIM | 4.238 / 4.659 / 3.526 | CrtSim | 2.940 / 3.226 / 3.195 | 300.586 / 300.586 | 0.000 |
| HSV Oscillator | 4.729 / 4.779 / 3.467 | FieldOscillator | 1.978 / 2.000 / 1.579 | 300.586 / 300.586 | 0.000 |
| Blend Plus | 6.176 / 6.648 / 3.377 | Grade | 1.692 / 1.777 / 1.807 | 490.430 / 490.430 | 0.000 |
| Broken FM | 12.160 / 13.580 / 3.216 | BrokenFM | 11.572 / 12.905 / 2.945 | 237.396 / 237.396 | 0.000 |
| Procedural Geometry | 4.290 / 4.444 / 2.623 | DistanceField | 2.861 / 2.962 / 1.601 | 174.023 / 174.023 | 0.000 |
| Cellular Current | 3.417 / 3.993 / 2.506 | FlowField | 0.719 / 0.847 / 0.840 | 554.184 / 554.184 | 0.000 |
| Color Mask | 4.459 / 4.944 / 2.196 | Blend | 0.974 / 0.985 / 0.979 | 427.148 / 427.148 | 0.000 |
| Format Master | 3.169 / 3.206 / 1.948 | Scatter | 2.439 / 2.462 / 1.677 | 237.305 / 237.305 | 0.000 |
| Rings | 3.720 / 3.854 / 1.612 | Warp | 1.317 / 1.355 / 0.768 | 363.867 / 363.867 | 0.000 |
| Grid Rot | 2.105 / 2.116 / 1.112 | GridRot | 0.788 / 0.796 / 0.794 | 300.586 / 300.586 | 0.000 |
| Folded Coordinates | 1.985 / 2.006 / 1.029 | Coordinates | 0.947 / 0.959 / 0.592 | 174.023 / 174.023 | 0.000 |
| Bucket Rot | 3.305 / 3.306 / 0.906 | BucketRot | 2.208 / 2.201 / 0.586 | 376.172 / 376.172 | 0.000 |
| Pixelate | 1.405 / 1.418 / 0.526 | Pixelate | 1.404 / 1.417 / 0.525 | 174.023 / 174.023 | 0.000 |
| Raster Loop | 0.055 / 0.065 / 0.056 | ChannelSplit | 0.024 / 0.029 / 0.022 | 0.136 / 0.136 | 0.000 |

## Interpretation

- Mean graph time declined by 41.5% relative to the archive and 42.4% relative to the rerun. Treat these as short, single-run measurements. GPU clocks were not locked. All 19 UHD graph means were below both baselines. The detector flags 20.2% of pooled GPU time as candidate work, with 6 of 19 patches contributing. This is an upper bound on the work involved, not a predicted gain.
- Tidal Memory has the largest target footprint. Its archived 91.60 ms frame drove up the mean. Median graph times were 13.38 ms in the archive and 10.14 ms now. Islands includes time spent waiting for CPU labeling. Its timestamp is not pure shader time.
- The [procedural cache profile](PROCEDURAL-CACHE-PROFILE.md) measured median graph times of 14.023 ms for Rupture Lab and 9.362 ms for Signal Cult - Feedback after caching. Current medians are 13.89 and 9.45 ms. Feedback's current graph took about 12.34 ms in the first five measured frames and 9.44 ms in the remaining seven. A longer capture with clock telemetry would help separate timing variation from changes in the patch.
- The archived target maxima agree with the control for all 19 UHD takes. Only Rupture Lab (+63.28125 MiB) and Signal Cult - Feedback (+0.375 MiB) use extra storage. The differences equal the optional cache charges. None of the individual exports exhausted the [shared budget](OPTIONAL-CACHE-BUDGET.md). The limit is shared across graphs, so concurrent live and replay use can be higher.
- Raster Rupture still has the highest individual mean self time. The CRT simulator grew from 2.940 to 3.195 ms in CRT SIM and from 2.488 to 2.831 ms in Feedback versus the archive. The control measured 3.226 and 2.492 ms respectively. Only the Feedback difference persists against both baselines. Recheck that stage under controlled clocks before inferring a regression.
