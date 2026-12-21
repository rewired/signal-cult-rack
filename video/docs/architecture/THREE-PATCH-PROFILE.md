# Rupture Lab, Feedback and Tidal Memory

## Measurement conditions

Baseline `4a85b9e`, isolated Windows Rack host on an NVIDIA GeForce RTX 2070, OpenGL 4.6, driver 610.88. The baseline uses the existing pass specializations. No 3D code or fixtures were included.

- Live timing uses the median of three run medians per version at 1920 × 1080. The order was A B B A A B, with A as baseline. Each run includes 12 warm-up frames and 48 measured frames with all monitor requests. Separate live comparison runs read back the first 12 frames from each monitor.
- Replay timing uses the root render request at 3840 × 2160 for one 16-frame take per version, with four warm-up frames omitted from timings. All 16 frames were checked before encoding. The comparison readback is outside the measured interval.
- Tables show median milliseconds per frame, summing repeated draws before computing medians. CPU intervals overlap GPU work and must not be added to GPU totals. The Islands read-and-label interval includes synchronization. CPU timings come from the host clock. GPU timings use timestamp queries.
- GPU clocks varied during these runs and some test jobs overlapped. Compare the unchanged passes as controls. UHD results are single-run observations. Small changes and absolute percentage gains are less reliable than image comparisons. The numbers do not estimate encoder throughput or shader compilation costs.

### Rupture Lab

| Stage | Live before | Live after | UHD before | UHD after |
| --- | ---: | ---: | ---: | ---: |
| display | 0.074 | 0.074 | 0.320 | 0.272 |
| effect | 2.977 | 2.865 | 16.149 | 10.766 |
| InterferenceField | 0.211 | 0.211 | 1.103 | 0.811 |
| ScopeTrail | 0.059 | 0.059 | 0.272 | 0.221 |
| history | 0.052 | 0.052 | 0.266 | 0.197 |
| surface | 0.778 | 0.778 | 4.217 | 3.092 |
| **Graph** | 4.176 | 4.066 | 22.381 | 15.405 |

### Signal Cult - Feedback

| Stage | Live before | Live after | UHD before | UHD after |
| --- | ---: | ---: | ---: | ---: |
| Blend | 0.260 | 0.260 | 1.033 | 1.042 |
| CrtSim | 0.637 | 0.637 | 3.291 | 2.885 |
| DistanceField | 1.021 | 0.387 | 5.429 | 1.790 |
| Feedback | 0.066 | 0.066 | 0.271 | 0.256 |
| Pixelate | 0.100 | 0.100 | 0.518 | 0.449 |
| Voronoi | 0.849 | 0.849 | 4.594 | 3.970 |
| VoronoiEdges | 0.858 | 0.858 | 4.633 | 4.004 |
| **Graph** | 3.810 | 3.174 | 19.816 | 14.438 |

### Tidal Memory

| Stage | Live before | Live after | UHD before | UHD after |
| --- | ---: | ---: | ---: | ---: |
| CPU / IslandLabels | 1.587 | 1.152 | 1.761 | 1.461 |
| CPU / IslandRead | 0.323 | 0.295 | 0.784 | 0.803 |
| BlurResolve | 0.092 | 0.074 | 0.339 | 0.341 |
| FastBlur | 0.567 | 0.445 | 2.101 | 2.103 |
| Grade | 0.231 | 0.202 | 0.873 | 0.873 |
| IslandMap | 0.335 | 0.260 | 1.215 | 1.216 |
| IslandMask | 0.029 | 0.022 | 0.058 | 0.059 |
| IslandReadAndLabel | 2.436 | 2.010 | 2.885 | 2.744 |
| IslandUpload | 0.080 | 0.080 | 0.123 | 0.127 |
| ReactionMap | 0.072 | 0.053 | 0.269 | 0.269 |
| ReactionSetup | 0.000 | 0.000 | 0.000 | 0.000 |
| ReactionStep | 0.042 | 0.033 | 0.045 | 0.044 |
| Relief | 0.136 | 0.109 | 0.508 | 0.507 |
| TimeRead | 0.184 | 0.139 | 0.688 | 0.688 |
| TimeStore | 0.033 | 0.029 | 0.091 | 0.091 |
| **Graph** | 4.266 | 3.502 | 9.256 | 9.082 |



## Changes and decisions

### Rupture Lab

The Effect shader skips seven echo samples and up to six copy generations where their respective gates contribute zero. Both final maxima remain in place. Explicit level-zero texture reads avoid implicit derivatives in the divergent branches. Surface, display and history retain their original semantics. A separate experiment skipping secondary smear samples changed pixels and was discarded.

### Signal Cult - Feedback

Most of the cost is upstream of the feedback loop. The Distance Field shader now specializes discrete shapes, combination and output choices while retaining dynamic controls. Each central program retains at most four such variants. Further combinations or failed links use the existing general implementation. Extra Voronoi shader variants did not consistently improve the two noise passes and were discarded. The feedback buffer, reset and bypass rules are unchanged.

### Tidal Memory

Islands skips eight cleared mask cells at a time during component discovery and adjacent-row searches. The implementation uses bounded, unaligned-safe loads and retains the original scan, voting and ID order. It does not delay masks by a frame. The profiler now separates readback, labeling, upload, outlet rendering, reaction steps, blur iterations, blur resolve and lighting. Repeated blur draws are summed per frame. `cpu.csv` reports the two host intervals separately from `draws.csv`.

## Correctness

- All 48 UHD replay frames matched the baseline in unsigned 16-bit RGBA readbacks. Live comparisons used the same representation for all 12 frames per monitor, before the timing window.
- Independent live reloads of Tidal Memory differed on the Relief monitor. The final comparison ran an independent baseline evaluation graph against the same live modules, controls and time as the optimized graph. Both monitor outputs matched. This check isolates rendering and does not establish deterministic playback of the audio patch across reloads.
- Additional tests covered the two Voronoi modes and Distance Field with changing options, 32-frame Raster Rupture sequences with five styles, mask and source views, all eight Islands maps and 600- and 240-frame feedback sequences with reset, bypass and multiple consumers. The tests compared live images with panel-free replay. Raster Rupture also matched the original implementation across the 32-frame fixture.
- Standalone CPU checks included 2,000 baseline comparisons of input masks, labels, region data and persistent IDs, plus tracking, limits, ID wrap and unaligned row tests.

No pixel tolerance was applied to the patch comparisons. Results apply to these inputs and this hardware. The test did not simulate driver compilation failure or other GPU architectures.
