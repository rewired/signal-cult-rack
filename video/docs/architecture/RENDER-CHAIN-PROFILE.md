# Signal Cult Video — render chain profile

The reference workload is 1080p live playback at 24 project frames per second on an NVIDIA GeForce RTX 2070, driver 610.88, OpenGL 4.6. No integrated GPU was available. This run uses the Phase 3 operations from `73a987e` with test-only timestamp hooks in an isolated Windows Rack host. The 3D modules are excluded.

**Defer general shader fusion.** The median candidate share is zero, below the 20% threshold. For a narrowly scoped experiment, Folded Coordinates is a simple two-pass case. Signal Cult - Feedback has the largest live candidate cost, but the two noise generators still need to compute their results. Timing their existing passes does not predict a speedup.

## Workloads

| Workload | Patches | With candidates | Median share | Pooled share | Linear groups only, pooled |
| --- | ---: | ---: | ---: | ---: | ---: |
| Preview 960 × 540 | 20 | 7 | 0.0% | 11.3% | 4.1% |
| Live 1920 × 1080 | 20 | 7 | 0.0% | 14.4% | 4.7% |
| Export 3840 × 2160 | 19 | 6 | 0.0% | 19.5% | 6.0% |

Pooled share divides the sum of candidate times by the sum of frame times. Each patch has equal weight in the median. Linear groups exclude entire trees with multiple incoming candidate branches. Both metrics include the final pass of each group. They describe the work involved, not the time saved by removing intermediate textures.

## Measured times

Times are mean GPU milliseconds per frame. Each workload cell shows total time / candidate time (share). The most expensive live module aggregates all its outlets and instances in the patch. Raster Loop retains a 64 × 36 output with a separate full-resolution live raster tap. Its native export is excluded from UHD statistics.

| Patch | Preview | Live | Export | Largest live self time (ms) |
| --- | ---: | ---: | ---: | --- |
| Blend Plus | 0.630 / 0.000 (0.0%) | 1.931 / 0.000 (0.0%) | 6.176 / 0.000 (0.0%) | BlendPlus 1.124 |
| Broken FM | 0.899 / 0.000 (0.0%) | 2.813 / 0.000 (0.0%) | 12.160 / 0.000 (0.0%) | BrokenFM 2.669 |
| Bucket Rot | 0.272 / 0.000 (0.0%) | 0.845 / 0.000 (0.0%) | 3.305 / 0.000 (0.0%) | BucketRot 0.549 |
| Cellular Current | 0.360 / 0.000 (0.0%) | 0.963 / 0.000 (0.0%) | 3.417 / 0.000 (0.0%) | ColorRamp 0.321 |
| Color Mask | 0.337 / 0.189 (56.1%) | 1.173 / 0.665 (56.7%) | 4.459 / 2.586 (58.0%) | Pattern 0.283 |
| CRT SIM | 0.283 / 0.000 (0.0%) | 0.906 / 0.000 (0.0%) | 4.238 / 0.000 (0.0%) | CrtSim 0.613 |
| Folded Coordinates | 0.153 / 0.152 (99.3%) | 0.449 / 0.448 (99.7%) | 1.985 / 1.985 (100.0%) | TransferFunction 0.261 |
| Format Master | 0.141 / 0.000 (0.0%) | 0.669 / 0.000 (0.0%) | 3.169 / 0.000 (0.0%) | Scatter 0.525 |
| Grid Rot | 0.144 / 0.000 (0.0%) | 0.440 / 0.000 (0.0%) | 2.105 / 0.000 (0.0%) | VectorScope 0.282 |
| HSV Oscillator | 0.286 / 0.228 (79.6%) | 0.963 / 0.775 (80.5%) | 4.729 / 3.781 (79.9%) | FieldOscillator 0.423 |
| Molten Tide | 0.444 / 0.000 (0.0%) | 1.404 / 0.000 (0.0%) | 6.576 / 0.000 (0.0%) | FastBlur 0.431 |
| Pixelate | 0.081 / 0.000 (0.0%) | 0.279 / 0.000 (0.0%) | 1.405 / 0.000 (0.0%) | Pixelate 0.277 |
| Procedural Geometry | 0.240 / 0.239 (99.6%) | 0.845 / 0.844 (99.9%) | 4.290 / 4.290 (100.0%) | DistanceField 0.561 |
| Quarter Turn | 0.419 / 0.129 (30.8%) | 1.139 / 0.353 (31.0%) | 5.082 / 1.544 (30.4%) | Noise 0.436 |
| Raster Loop | 0.581 / 0.028 (4.9%) | 1.318 / 0.027 (2.0%) | 0.055 / 0.041 (75.6%) (native) | ChannelSplit 0.759 |
| Rings | 0.268 / 0.000 (0.0%) | 0.879 / 0.000 (0.0%) | 3.720 / 0.000 (0.0%) | Warp 0.327 |
| Rupture Lab | 1.340 / 0.000 (0.0%) | 4.658 / 0.000 (0.0%) | 18.289 / 0.000 (0.0%) | RasterRupture 4.044 |
| SDF Boolean | 0.531 / 0.000 (0.0%) | 1.821 / 0.000 (0.0%) | 7.700 / 0.000 (0.0%) | DistanceField 1.084 |
| Signal Cult - Feedback | 1.117 / 0.550 (49.2%) | 4.096 / 2.053 (50.1%) | 15.823 / 11.323 (71.6%) | Noise 1.801 |
| Tidal Memory | 4.831 / 0.000 (0.0%) | 8.240 / 0.000 (0.0%) | 21.885 / 0.000 (0.0%) | Islands 6.971 |

## Live candidates

Numbers in brackets are zero-based outlet indices. The two Noise inputs in Signal Cult - Feedback are distinct instances. A shared mask consumed by a second monitor stays materialized.

- **Color Mask** — `(ColorRamp[0] + Key[0]) -> Blend[0] (48/48)`
- **Folded Coordinates** — `Coordinates[0] -> TransferFunction[0] (48/48)`
- **HSV Oscillator** — `(FieldOscillator[3] + FieldOscillator[1]) -> ColorSynth[0] (48/48)`
- **Procedural Geometry** — `Noise[0] -> DistanceField[2] (48/48)`
- **Quarter Turn** — `VideoQuantizer[2] -> ColorRamp[0] (48/48)`
- **Raster Loop** — `ChannelJoin[0] -> Grade[0] (48/48)`
- **Signal Cult - Feedback** — `(Noise[1] + Noise[1]) -> Blend[0] (48/48)`

## Where time goes

The three largest live module costs are Islands in Tidal Memory (6.971 ms), Raster Rupture in Rupture Lab (4.044 ms) and Broken FM (2.669 ms). None is inside a detected group. Start by separating the GPU readback, CPU analysis and upload intervals in Islands before changing any algorithm.

The export graph for Signal Cult - Feedback has no second monitor consuming the Distance Field mask. This allows both Noise outputs and the mask to feed one Blend candidate group. It covers 11.323 ms of the 15.823 ms render at UHD. In the live graph the mask must remain available separately. These are different workloads.

## Measurement and limits

- Each live run starts in a fresh host. Start PatchMaster where present, step 2,000 audio samples per project frame at 48 kHz, request all monitors and raster taps. Discard 12 of 60 frames, leaving 2 seconds of project time per patch. Preview uses the same graph with a smaller canvas. Neither measures Rack UI drawing or real-time scheduling.
- Export uses the existing 16-frame take fixtures in patch list order, 24 fps and 10-bit FFV1. Discard four frames, leaving 0.5 seconds per patch. Measure only the take's root render, excluding queue polling, packing, transfer to the encoder and file writing. Takes may select fewer outputs than the live monitors. The short windows do not cover every animation state.
- GpuMeter timestamp pairs enclose render requests. Subtract immediate child intervals from each parent. Include unassigned time in the live denominator. Finish once per measured frame before reading timestamps. Synchronization, readbacks and idle gaps inside an interval can contribute to elapsed GPU time. These numbers do not isolate shader ALU time.
- Require adjacent active passes, identical dimensions, same-coordinate sampling and one consumer per upstream outlet. Repeated reads, including cached requests, block that edge. Retain shared input textures prepared for several generator outputs. Exclude scan/history, contour reductions, transformed SDF operands, center samples, oscillator tables, Blend+ routing and clears. A single-pass Distance Field without contour fitting can qualify. Precision boundaries require explicit rounding and pixel validation before any actual fusion. The detector does not establish hardware resource feasibility.
- For a rerun, build `video/tests/chain_profile.cpp` in place of the Video plugin translation unit in the isolated batch host. Set `SC_PROFILE_WIDTH` to 960, 1920 or 3840. Call `profileGraph` once per loaded patch, saving each result.txt as a separate `<patch>.vcv.txt`. Export expects numbered take files in the same order with Raster Loop at index 15. Use a disposable profile for the generated movies.
- Run `python video/tests/render_chains.py preview/results live/results export/results --out analysis` to generate chains.csv and self.csv. Run `python video/tests/test_render_chains.py` for the synthetic graph checks.
