# Islands — scanline labeling profile

## Result

On Tidal Memory, the median CPU time for region labeling and tracking dropped by 42% live and 42% during export. The new implementation claims contiguous horizontal runs, accumulates pixel counts and coordinate sums as integers, and searches both neighboring rows. With eight-way connectivity the search extends by one column on each side. The first pixel of each component still determines scan order. The existing overlap voting, ID assignment, table layout, mask shader and output shaders are unchanged.

The measurements below compare a fresh build of the pixel queue from `0a2bc86` with the run queue. All values are medians in milliseconds per frame. Use this paired baseline for comparisons. Earlier profiling runs used different instrumentation and scheduling conditions.

| Interval | Live before | Live after | Export before | Export after |
| --- | ---: | ---: | ---: | ---: |
| Synchronous mask read | 0.345 | 0.461 | 0.815 | 0.802 |
| CPU labeling and tracking | 2.781 | 1.608 | 3.965 | 2.291 |
| Map allocation and table construction | 0.002 | 0.002 | 0.003 | 0.003 |
| Texture setup and upload submission | 0.115 | 0.111 | 0.236 | 0.221 |
| Islands exclusive GPU interval | 4.117 | 2.912 | 7.007 | 5.292 |
| Whole patch render interval | 5.693 | 4.481 | 13.009 | 10.898 |

The first four rows use steady-clock intervals on the render thread around the read, analysis, table preparation and uploads. The last two use GPU timestamps. They include synchronization gaps and may overlap CPU work. Do not add the two sets of timings. The live read interval increased in this sample. The algorithm preserves same-frame readback and adds no frame delay.

## Workload and scope

- Isolated Windows Rack host, NVIDIA GeForce RTX 2070, driver 610.88, 24 project fps, 48 kHz, Tidal Memory. The analysis mask had 409,440 cells per frame at both resolutions.
- Live at 1920 × 1080 with all monitor requests, 12 warm-up frames and 48 measured frames. Take export at 3840 × 2160 with four warm-up frames and 12 measured frames. The export interval measures the root graph without encoding and file output.
- One short run per configuration. An upload outlier in the original UHD run raised its mean upload time to 1.310 ms. Medians reduce the influence of this outlier. Relative gains depend on region geometry. Fragmented masks can produce as many runs as active cells, with more queue storage per entry.
- The [render chain profile](RENDER-CHAIN-PROFILE.md) describes the timestamp accounting. For this comparison an isolated build also timed the four CPU intervals in IslandsState. Production builds have no extra timing or reference code.

## Correctness

- Compared the original and new labelers over 2,500 generated masks, including randomized sequences, changing dimensions, resets, tracking transitions, both connectivity modes, large filled regions and the 65,535-region limit. Compared the consumed mask, labels, persistent IDs, bounds, areas, coordinate sums, next ID and overflow flag.
- Rendered Pattern into Islands for 12 frames at each of 64 × 32 and 1920 × 1080. All eight maps matched byte for byte between implementations, 96 RGBA images per resolution. Each build also compared live to panel-free take replay, requesting additional outputs in reverse order. The 4K run measured performance only.
- Regression tests in `video/tests/island_labels.cpp` cover an overhanging bridge and diagonal contact. The Rack performance suite exercises all eight maps in `checkIslandMaps`.
