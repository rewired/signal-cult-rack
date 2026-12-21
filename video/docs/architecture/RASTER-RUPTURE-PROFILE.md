# Raster Rupture — pass profile and pixel checks

Rupture Lab, NVIDIA GeForce RTX 2070, driver 610.88, OpenGL 4.6, Windows, 24 project fps. The baseline uses the shaders from `cd5f8d2` and the original source-view draw. The comparison host adds GPU timestamp boundaries to both paths.

| GPU interval, ms | Live 1080p before | Live after | Export UHD before | Export after |
| --- | ---: | ---: | ---: | ---: |
| Surface | 0.789 | 0.784 | 3.110 | 3.090 |
| Effect | 3.121 | 3.002 | 12.452 | 11.951 |
| Display | 0.088 | 0.075 | 0.317 | 0.270 |
| History | 0.062 | 0.053 | 0.228 | 0.197 |
| Raster Rupture exclusive | 4.063 | 3.918 | 16.114 | 15.511 |
| Patch render | 4.675 | 4.530 | 18.427 | 17.811 |

Live values are the medians of five run medians per version. Each run requests all monitors and measures 48 frames after 12 warm-up frames. The order was A B B A A B B A A B, where A is the baseline. Export measures the render graph of a single 16-frame take per version after four warm-up frames, excluding encoding and disk I/O. Pixel readback for the UHD comparison ran in a separate export. Individual pass medians need not sum to the module median. Small changes, particularly in Surface, are within run-to-run variation.

## Changes

- Surface avoids evaluating clump noise when damage is zero and skips horizontal cut noise when either damage or fiber is zero. Rupture Lab uses nonzero settings, so this optimization primarily affects other settings.
- Effect reads the route mask once per routing function call and reuses the primary echo and copy samples when Cross is zero. Keep the smear loop and its accumulation order unchanged. More aggressive changes produced measurable differences in the feedback sequence.
- Display samples the mask only in mask view. History takes the source branch before the mask work. Source view reuses the normalized history copy, saving one fullscreen draw. The material and feedback passes still run in every view.
- The profiling build records GPU timestamp boundaries for all four stages. The chain analyzer exports per-stage mean and median milliseconds in `rupture.csv` for traces with those markers. Stage intervals are part of the module self time and must not be added to it.

## Verification

A Pattern source, a separate animated mask and a translucent ink input drive 32 frames at 64 × 32 and 1920 × 1080. The sequence covers all five styles, mask origins and channels, inversion, zero and nonzero Cross, evolving feedback and varying copy counts, and returns from source and mask views. The original and optimized live outputs match byte for byte. Both versions match their panel-free take replays. The additional source-view assertion allows one normalized 16-bit step when comparing the output with its half-float input. The before/after comparison uses no tolerance.

A separate 3840 × 2160 replay of Rupture Lab matched on all 16 RGBA16 frames before encoding. The 4K run compares two take replays. The direct live/replay checks use the two smaller sizes. No integrated GPU or other driver was tested.
