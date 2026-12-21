# Broken FM GPU profile

## Example patch

Measured on Windows in an isolated Rack host with a GeForce RTX 2070, OpenGL 4.6 and NVIDIA driver 610.88. The baseline uses the shared shader from a69db20. The default keeps paired scan off. The paired column enables the existing option on top of the optimized shaders. The test excluded 3D.

| GPU time in ms | Live 1080p before | Default | Paired | UHD replay before | Default | Paired |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Seed | 0.216 | 0.061 | 0.058 | 0.837 | 0.180 | 0.192 |
| Prefix (all draws) | 2.330 | 0.566 | 0.409 | 9.933 | 2.256 | 1.529 |
| Render | 0.246 | 0.112 | 0.107 | 0.966 | 0.324 | 0.354 |
| Broken FM exclusive | 2.807 | 0.755 | 0.584 | 11.759 | 2.779 | 2.083 |
| Graph | 2.952 | 0.948 | 0.766 | 12.306 | 3.332 | 2.702 |

The prefix scan accounted for roughly 84% of the original module time. A dedicated GLSL 1.30 program reads integer texels from the R32F or RG32F atlas and preserves the binary addition order. The existing paired option reduces 12 UHD scan draws to six. Older GL contexts and failed links retain the shared scan shader. The other six stages use lazily linked specializations of the existing fragment shader with fallback to the shared program. Programs are released with the evaluation state.

The isolated host ran baseline, default and paired twice in that order. Each cell gives the median of two run medians. Live requests the monitor for 60 frames and discards the first 12. Replay uses a 16-frame 3840 × 2160 take and discards the first four for timing. Graph timing in replay covers the root render request, excluding encoding and file output. Exclusive time subtracts upstream requests. GPU timestamps include instrumentation overhead. Independent medians need not add up. These measurements do not estimate compile latency, wall-clock export speed or performance on other GPUs.

## Optional passes

The example leaves these stages inactive. A second Pattern modulates Broken FM in a separate 16-frame 1080p live fixture. Figures are medians of the two active-frame medians in ms, summing repeated taps per frame. The short sequence varies settings and includes first use, so these numbers are indicative.

| Stage | Active frames | Before | Default | Paired |
| --- | ---: | ---: | ---: | ---: |
| fm.tap | 7 | 0.999 | 0.253 | 0.253 |
| fm.history | 13 | 0.307 | 0.104 | 0.103 |
| fm.persistence | 11 | 0.267 | 0.071 | 0.070 |
| fm.mix | 5 | 0.293 | 0.086 | 0.086 |

The chain profiler exports all seven stages to `broken_fm.csv`. The standard CSV includes inactive frames as zeros. It excludes Field Oscillator scans.

## Image checks

- The two-Pattern test covers PM, FM, zero deviation, horizontal, vertical and oblique scans, both feedback models, persistence and dry/wet changes. At 258 × 146 and 1920 × 1080 all 16 frames per sequence matched the baseline live RGBA float readback exactly. Replay matched live for the output and probed source and created no panels.
- A separate UHD replay of the example compared every frame, including warm-up, before encoding as RGBA unsigned 16-bit values. All 16 frames matched the baseline in each run. UHD was a replay-to-replay comparison.
- The hardware run exercised the GL 4.6 path. Older contexts and shader link failure were not simulated.
