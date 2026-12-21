# UHD replay after compact grayscale support

All 20 example takes passed in the isolated Windows Rack host on a GeForce RTX 2070, OpenGL 4.6, driver 610.88. The summaries include 19 UHD outputs. Raster Loop produces 64 × 36 pixels at its native output and appears separately in the tables. No 3D workloads were used.

## Method

The [previous suite](UHD-CACHE-PROFILE.md) provides the Phase 4 control and the previous UHD measurements. The fresh runs use the same numbered take files, 16 frames at 24 fps and 10-bit FFV1. The previous build was rerun from its archived profiling binary. Two runs of `3ed73c0` bracketed a run of its parent `6614b76`. The external Raster Rupture shaders were checked against each revision. Preliminary runs with stale shader assets were discarded.

Timing uses frames 4–15. The graph interval covers the root request before packing and encoding. Module self time subtracts direct child requests and sums instances and outputs by model. GPU timestamps can include synchronization and CPU work, especially for Islands. Clocks were unlocked. Each patch has equal weight. Current time is the mean of runs A and B. The median below is across patch means.

Target payload is the maximum of 16 frame-end counter samples per patch, in MiB. It includes the optional cache and export packing targets. It excludes driver overhead, encoder storage and peaks between samples. These counters do not measure total VRAM residency.

## Results

| Build | Mean graph ms | Median ms | Mean target MiB | Largest target MiB |
| --- | ---: | ---: | ---: | ---: |
| Phase 4 control `0a2bc86` | 6.981 | 4.779 | 401.342 | 998.290 |
| Previous profile `8a1ff95` | 4.018 | 3.216 | 404.692 | 998.290 |
| Fresh control `8a1ff95` | 3.995 | 3.191 | 404.692 | 998.290 |
| Parent `6614b76` | 3.636 | 2.857 | 388.004 | 744.953 |
| Current A `3ed73c0` | 4.144 | 3.229 | 388.004 | 744.953 |
| Current B `3ed73c0` | 3.848 | 2.791 | 388.004 | 744.953 |
| Current combined | 3.996 | 3.161 | 388.004 | 744.953 |

## GPU intervals

All columns use milliseconds per frame. Old refers to the previous UHD profile at `8a1ff95`. The last two columns compare the same module, selected by its current mean self time.

| Patch | Old graph | Current A | Current B | Current mean | Largest current contributor | Old self | Current self |
| --- | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| Rupture Lab | 13.939 | 14.475 | 15.892 | 15.183 | RasterRupture | 12.864 | 14.006 |
| Signal Cult - Feedback | 10.648 | 11.362 | 10.139 | 10.750 | Noise | 4.387 | 4.459 |
| Tidal Memory | 10.144 | 10.240 | 7.353 | 8.797 | Islands | 5.674 | 4.366 |
| Molten Tide | 5.719 | 5.724 | 5.410 | 5.567 | FastBlur | 2.043 | 2.000 |
| SDF Boolean | 3.963 | 4.828 | 3.880 | 4.354 | DistanceField | 2.112 | 2.345 |
| Quarter Turn | 3.880 | 3.879 | 3.847 | 3.863 | Noise | 2.065 | 2.057 |
| HSV Oscillator | 3.467 | 3.457 | 3.343 | 3.400 | FieldOscillator | 1.579 | 1.554 |
| Blend Plus | 3.377 | 3.364 | 3.161 | 3.262 | Grade | 1.807 | 1.756 |
| Broken FM | 3.216 | 3.229 | 3.222 | 3.225 | BrokenFM | 2.945 | 2.953 |
| CRT SIM | 3.526 | 3.531 | 2.791 | 3.161 | CrtSim | 3.195 | 2.853 |
| Procedural Geometry | 2.623 | 2.614 | 2.591 | 2.603 | DistanceField | 1.601 | 1.588 |
| Cellular Current | 2.506 | 2.620 | 2.374 | 2.497 | FlowField | 0.840 | 0.838 |
| Color Mask | 2.196 | 2.269 | 2.027 | 2.148 | Blend | 0.979 | 0.943 |
| Format Master | 1.948 | 1.948 | 1.942 | 1.945 | Scatter | 1.677 | 1.675 |
| Rings | 1.612 | 1.615 | 1.604 | 1.609 | Warp | 0.768 | 0.765 |
| Grid Rot | 1.112 | 1.114 | 1.104 | 1.109 | GridRot | 0.794 | 0.792 |
| Folded Coordinates | 1.029 | 1.030 | 1.010 | 1.020 | Coordinates | 0.592 | 0.587 |
| Bucket Rot | 0.906 | 0.906 | 0.901 | 0.903 | BucketRot | 0.586 | 0.585 |
| Pixelate | 0.526 | 0.527 | 0.523 | 0.525 | Pixelate | 0.525 | 0.524 |
| Raster Loop | 0.056 | 0.056 | 0.055 | 0.056 | ChannelSplit | 0.022 | 0.021 |

## Target changes

| Patch | Old MiB | Parent MiB | Current MiB | Change vs old MiB |
| --- | ---: | ---: | ---: | ---: |
| Tidal Memory | 998.290 | 744.953 | 744.953 | -253.337 |
| Molten Tide | 490.875 | 427.371 | 427.371 | -63.504 |
| Cellular Current | 554.184 | 553.948 | 553.948 | -0.237 |
| Raster Loop | 0.136 | 0.097 | 0.097 | -0.040 |

The other 16 UHD patches retain the previous target footprint. Mean target payload fell by 16.688 MiB (4.1%). Tidal Memory still sets the maximum. Its reduction combines the [simulation and blur changes](TIDAL-MEMORY-TARGETS.md) with three [compact Islands maps](ISLANDS-GRAYSCALE.md).

All 20 maxima already match the direct parent. The additional sampling support in `3ed73c0` produces no further target savings on these specific graphs. The shared cache budget and render-target payload are separate metrics.

## Interpretation

- Mean graph time changed by -0.5% against the previous profile and +0.03% against its fresh control. The difference against the direct parent was +9.9%. Both current runs were slower than the parent run. The spread between current runs exceeded the change against the previous profile. These short captures cannot isolate the cost of the new sampling checks.
- Only Tidal Memory contains Islands and only Raster Loop contains Channel Split in the recorded model lists. Those are the two producers covered by the grayscale work. The suite has little coverage of newly eligible fan-out. Use the dedicated grayscale fixtures to exercise those destinations.
- Raster Rupture remains the largest contributor. In Rupture Lab its effect pass averaged 11.166 and 12.242 ms in the two runs. The unchanged surface pass also varied from 1.774 to 1.968 ms. The upstream Interference Field took 0.852 and 0.945 ms. Retest this patch under stable clocks before attributing the higher self time to the shader or sampling code.
- Islands in Tidal Memory had median self times of 3.687 and 3.288 ms against 5.515 ms previously. Frame 8 of run A reached 27.601 ms at the graph root. The read-and-label interval accounted for 21.443 ms, including synchronization. The outlier remains in all means.
- In SDF Boolean, Distance Field and SDF Boolean contributed most of the change. The two current graph means differ substantially. CRT SIM also varied between runs. Neither short comparison establishes a stable change in throughput.

The local evidence bundle contains all six sets of raw traces, the analysis scripts, an interactive table, frame times and per-module self times. The profiler measures take replay only. Live rendering and pixel equivalence are covered separately in the [grayscale verification](ISLANDS-GRAYSCALE.md).
