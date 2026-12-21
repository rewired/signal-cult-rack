# Raster Rupture at 3840 × 2160

Rupture Lab, isolated Windows Rack host, GeForce RTX 2070, driver 610.88, OpenGL 4.6. Baseline shaders from `71bf5dd` with separate display and history draws. The same test host records timestamps for both paths. No 3D modules are in the test graph.

## Changes

- Effect evaluates the tear warp directly at its integral noise lattice coordinate. Echoes and copy generations skip the secondary fetch when the cross gate is closed. Zero dirt, zero feedback and inactive scratches bypass their unused noise calculations. Keep all 20 smear taps and their accumulation order. Four experimental smear variants changed pixels and were discarded.
- Display and source history share one draw with two normalized RGBA16 outputs for effect and mask views. Source view still uses the history copy directly. The separate path remains available for reference rendering and incomplete dual-output framebuffers. The second attachment is detached after use. This requires no new texture or cache reservation.
- Surface keeps its existing conditional paper cache. Rebuilding the paper field is timed separately. The profiler records the combined output as `displayHistory`. For comparison, the old output cost sums display and history per frame before taking medians.

## GPU intervals in milliseconds

| Interval | Live baseline | Live current | Paired replay baseline | Paired replay current |
| --- | ---: | ---: | ---: | ---: |
| Surface, warm | 2.165 | 1.988 | 1.693 | 1.692 |
| Effect | 13.518 | 12.575 | 10.774 | 10.693 |
| Display and history | 0.537 | 0.457 | 0.468 | 0.393 |
| Module self | 16.220 | 15.023 | 12.938 | 12.781 |
| Patch render | 17.560 | 16.263 | 14.015 | 13.860 |
| Paper construction per run | 1.977 | 1.976 | 1.463 | 1.466 |

Live uses A B B A order. Each run renders 32 frames at 24 project fps. The first 16 are read back for comparison, then 16 are measured without pixel readback. The table shows the median of two run medians for each version. GPU clocks were not locked. The unchanged surface pass is a control for scheduling and clock variation.

Paired replay uses two independent panel-free exports of the same 16-frame take. Render order alternates each frame. The first four frames warm up the programs and targets. Timings cover the root request before packing and encoding. Module self time subtracts immediate child requests. Effect ends at the display draw boundary and includes output setup. The paper row includes warm-up. Medians need not sum.

## Pixel checks

- The permanent test compares the combined and separate output paths live and in panel-free replay for two 32-frame sequences at 64 × 32. It changes styles, views, mask selection, inversion, copy count, cross, damage, echoes and strips. The second sequence also changes feedback, fiber and dirt.
- A separate six-frame 4K fixture with animated source, mask and translucent ink compares float RGBA values directly between live and replay for each shader version and between versions. It includes a switch to source view and back.
- Rupture Lab compares all four normalized 16-bit components with no tolerance on 16 live frames per optimized run and all 16 take frames before encoding. The paired replay also checks every frame. No differences were observed. The cache and full-budget regression fixtures passed.

The two generic 32-frame status lines in the raw fixture log are fixed labels inherited from the small test. The UHD override actually runs six frames per version. Files named pair0 and pair1 are the interleaved reference and current exports. In the other traces, v0 and v1 identify the same versions. The first number gives run order.

## Result

In paired replay all 12 measured frame pairs favored the new path. Median self time fell by 0.157 ms (1.2%). The combined output saved 0.074 ms (15.9%) and effect fell by 0.080 ms. The unchanged surface varied by less than 0.001 ms in this comparison. Its larger variation in the live runs means the live difference cannot be attributed entirely to the patch. The effect remains about 84% of self time. These results cover one GPU and driver.

## Follow-up at 1893588

The next comparison uses the combined display and history path in both versions. Only the effect fragment shader changes. The test uses Rupture Lab on the same RTX 2070 and driver, at 3840 × 2160. It excludes 3D.

- Three noise evaluations use an integer time slice for the second coordinate. The interpolation weight on the second row is zero. Evaluating two lattice hashes instead of four at each site saves six hashes per pixel. The x interpolation stays in the original order.
- With Cross at zero, secondary smear samples use the existing displaced position throughout the loop. This improves texture locality while retaining the two sample expressions, all 20 weights and the accumulation order. Nonzero Cross retains the perpendicular axis. The optimization adds no pass, cache or target.
- The first 14 smear experiments all changed the internal normalized feedback texture in the 16-frame test. They were discarded. The selected combination passed both the intermediate and output checks.

### Paired effect timings

| Test | Pairs | Baseline median ms | Revised median ms | Change | Faster pairs |
| --- | ---: | ---: | ---: | ---: | ---: |
| Live draw | 64 | 10.8610 | 10.1586 | -6.47% | 64 |
| Take replay | 12 | 10.6894 | 10.0417 | -6.06% | 12 |

Live timing alternates the order of the two draws within each frame. Both draws receive the same source, material and history. Each of two 64-frame runs compares all RGBA16 effect pixels in frames 0–15 and 48–63 and times the draws in frames 16–47 without readback. The live timestamps bracket the draw only. The replay timestamps include pass setup and stop at the display draw. Compare versions within each row.

Two independent panel-free exports alternated order on each frame of the same take. The first four frames warmed up the graph. Median replay module self time fell from 12.7775 to 12.1302 ms and graph time from 13.8577 to 13.2096 ms. These intervals overlap and must not be added.

Separate live A B B A runs were noisy. The unpaired median of run medians was 11.36 ms for A and 11.79 ms for B. The unchanged surface pass also varied. Use the same-frame measurements to assess the draw. End-to-end live throughput was not established.

### Equality checks

The separate live runs compared the internal effect target and monitor output on 16 frames per revised run. Replay compared both targets on all 16 paired frames before encoding, with additional separate output comparisons. The animated fixture compared float RGBA values live and in detached replay across builds for six UHD frames and 32 small frames. It changes Cross, angle, masks, translucent ink, feedback, damage, echoes and strips. All comparisons matched without a pixel tolerance. The separate history, paper cache and exhausted-budget regressions passed. The measured gain is specific to the tested patch, GPU and driver.
