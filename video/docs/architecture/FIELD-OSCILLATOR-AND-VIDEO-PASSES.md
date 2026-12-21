# Field Oscillator and shared video pass profile

Windows, NVIDIA GeForce RTX 2070, driver 610.88, OpenGL 4.6. Baseline revision f019d58 includes the Broken FM and Raster Rupture changes. An isolated Rack host used the shared reference shader and the specialized implementation on separate graph instances. The 3D modules were excluded.

## Field Oscillator

The modulated fixture connects Pattern to FM, hard sync, PM and the wavetable input. It exercises horizontal, vertical, angled and LFO modes with a negative rate. Live timing below shows median GPU milliseconds per active frame at 1920 × 1080. The output timing covers the selected waveform. The three additional outputs were probed separately for correctness.

| Stage | Active frames | Reference | Default | Paired scan |
| --- | ---: | ---: | ---: | ---: |
| Spatial seed | 12 | 0.285 | 0.088 | 0.086 |
| Scan, summed per frame | 12 | 2.909 | 0.819 | 0.601 |
| LFO clock | 4 | 0.278 | 0.063 | 0.075 |
| Selected output | 16 | 0.529 | 0.386 | 0.385 |

The oscillator sums frequency increments and takes the maximum of sync positions. Its specialized scan keeps this distinction and the existing paired-scan setting. Broken FM can sum both components in its own program. The HSV Oscillator example uses two oscillators without the modulated scan. In the separate Field Oscillator run their combined 1080p self time fell from 0.530 to 0.426 ms.

The modulated sequence matched the reference on the selected output at 258 × 146 and 1920 × 1080 for all 16 frames with pairing off and on. All four outputs matched live versus panel-free replay. The smaller automated test also compares all four outputs against the original implementation. The HSV Oscillator take matched for all 16 UHD frames with pairing off and on.

## Shared OpenGL passes

The shared program now links a constant-mode variant on first use for 37 passes. Program sharing remains scoped to the current GL context. A failed link falls back to the original shader. Preview, Blend and Grade retain their existing optional switch. No pass fusion, texture format, graph topology or history change was needed.

The example suite measured 60 live frames per version with 12 warm-up frames and 16 replay frames with four warm-up frames. Entries are GPU medians in milliseconds. Live covers all monitor requests at a target width of 1920. Replay measures the root request before packing and encoding. Raster Loop has a native 64 × 36 replay output. The other 19 replay outputs were 3840 × 2160.

| Example | Live before | Live after | Replay before | Replay after |
| --- | ---: | ---: | ---: | ---: |
| Blend Plus | 2.153 | 1.026 | 6.936 | 2.963 |
| Broken FM | 0.953 | 0.830 | 3.696 | 3.097 |
| Bucket Rot | 1.098 | 0.286 | 4.038 | 0.908 |
| Cellular Current | 1.231 | 0.824 | 4.138 | 2.620 |
| Color Mask | 1.275 | 0.614 | 4.848 | 2.289 |
| CRT SIM | 1.181 | 0.921 | 4.517 | 3.478 |
| Folded Coordinates | 0.528 | 0.274 | 1.984 | 1.019 |
| Format Master | 0.774 | 0.448 | 3.180 | 1.946 |
| Grid Rot | 0.575 | 0.315 | 2.184 | 1.242 |
| HSV Oscillator | 1.257 | 0.899 | 4.775 | 3.444 |
| Molten Tide | 1.830 | 1.569 | 6.752 | 5.752 |
| Pixelate | 0.369 | 0.138 | 1.418 | 0.527 |
| Procedural Geometry | 1.154 | 0.957 | 4.418 | 3.697 |
| Quarter Turn | 1.514 | 1.029 | 5.695 | 3.872 |
| Raster Loop | 1.561 | 0.596 | 0.077 | 0.055 |
| Rings | 0.963 | 0.438 | 3.687 | 1.602 |
| Rupture Lab | 4.719 | 4.421 | 24.711 | 17.094 |
| SDF Boolean | 2.380 | 2.025 | 8.906 | 6.284 |
| Signal Cult - Feedback | 4.361 | 4.978 | 20.722 | 17.156 |
| Tidal Memory | 4.585 | 4.308 | 9.871 | 9.362 |

Across patches the median relative reduction was 32.5% live and 32.0% for the 19 UHD replays. The initial paired runs are a screening measurement. Other test jobs overlapped parts of the run. Small differences and the results for individual expensive shaders are sensitive to GPU clocks and load. The initial live regression on Signal Cult - Feedback did not repeat. A separate A B B A A B run with A as baseline gave 4.132 ms before and 3.835 ms after, using the median of three run medians.

## Per-pass breakdown

These values sum the per-patch medians in ms for each shared draw stage across the corresponding corpus. Repeated calls and multiple instances are summed within a frame first. A zero median can occur when a cached stage runs in fewer than half of measured frames. This table includes unchanged controls such as Blend, Grade and the dedicated Fast Blur program. It excludes the small Raster Loop replay.

| Stage | Live before | Live after | UHD before | UHD after |
| --- | ---: | ---: | ---: | ---: |
| Blend | 0.482 | 0.487 | 1.851 | 1.857 |
| BlendPlus | 1.273 | 0.387 | 3.659 | 0.890 |
| BucketDamage | 0.338 | 0.080 | 1.378 | 0.286 |
| BucketMix | 0.361 | 0.088 | 1.296 | 0.297 |
| ChannelJoin | 0.016 | 0.010 | 0.000 | 0.000 |
| ChannelSplit | 0.897 | 0.286 | 0.000 | 0.000 |
| ColorRamp | 1.173 | 0.538 | 4.497 | 2.028 |
| ColorSynth | 0.469 | 0.332 | 1.817 | 1.283 |
| Coordinates | 0.503 | 0.312 | 1.901 | 1.184 |
| DistanceField | 3.159 | 3.387 | 13.193 | 11.662 |
| FastBlur | 1.203 | 1.202 | 4.453 | 4.459 |
| Feedback | 0.481 | 0.162 | 1.842 | 0.559 |
| FieldOscillator | 0.521 | 0.398 | 1.992 | 1.549 |
| Grade | 0.714 | 0.719 | 2.636 | 2.493 |
| InterferenceField | 0.336 | 0.216 | 1.729 | 0.810 |
| Key | 0.201 | 0.071 | 0.775 | 0.268 |
| Noise | 3.509 | 3.647 | 15.659 | 13.137 |
| Palette | 0.205 | 0.072 | 0.778 | 0.270 |
| Pattern | 1.713 | 0.631 | 5.901 | 1.997 |
| Pixelate | 0.660 | 0.268 | 2.803 | 0.971 |
| ReadRaster | 0.014 | 0.007 | 0.000 | 0.000 |
| ScatterResolve | 0.819 | 0.209 | 3.043 | 0.800 |
| ScopeTrail | 1.262 | 0.281 | 5.086 | 1.036 |
| SdfBoolean | 0.603 | 0.381 | 2.329 | 1.192 |
| SdfBounds | 0.297 | 0.273 | 0.867 | 0.748 |
| TimeRead | 0.328 | 0.182 | 1.258 | 0.681 |
| TimeStore | 0.086 | 0.033 | 0.284 | 0.090 |
| TransferFunction | 0.270 | 0.114 | 1.034 | 0.430 |
| Transform | 0.230 | 0.072 | 0.869 | 0.269 |
| Warp | 0.324 | 0.198 | 1.279 | 0.758 |

The chain profiler exports these stages in `draws.csv` alongside `self.csv`, `rupture.csv` and `broken_fm.csv`. The timing run used the same shader variants before a cache storage change and a GL state restoration fix. The final cache uses a sparse map. The state guard checks whether a previously bound program still exists before restoring it. The original vector test exposed an invalid program handle after a pending deletion. The targeted deletion test, both vector chains, 600-frame Color Source feedback and 240-frame Pattern feedback all passed on the final build with driver error reporting enabled.

### Additional fixture timings

These stages are absent from the example timing table. The focused 64 × 32 live fixtures report the median per draw in microseconds on the optimized path. These small-frame measurements include timestamp overhead and cannot predict UHD performance. The scanline readback pass ReadRow was verified in the separate draw audit outside the timed monitor request.

| Stage | Draws | Median µs |
| --- | ---: | ---: |
| ColorCenter | 13 | 5.664 |
| Composite | 8 | 16.896 |
| Curves | 63 | 5.408 |
| DistanceTransform | 72 | 6.912 |
| Filter | 16 | 8.592 |
| MediaResize | 1 | 17.344 |
| OscillatorClock | 6 | 6.768 |
| OscillatorScan | 18 | 6.272 |
| ScanPrefix | 120 | 4.512 |

## Coverage and limits

- All 320 replay frames matched the baseline in pre-encoder unsigned RGBA16 readbacks, including warm-up frames. This is a comparison between replay versions.
- An independent instrumented build drew the original and specialized paths into the same viewport with identical inputs. All 2,591 paired float readbacks across 37 pass types matched during live and replay fixtures and four live frames per example. This audit was separate from timing.
- The focused tests compare outputs and intermediate images live against replay. They include branches, masks, inserts, field inputs, feedback, scan conversion, reaction diffusion, vector rendering and a still image in Media. No extended movie decode or hardware sharing benchmark was run here.
- Splice and Video Receive reject take capture as live-only sources. Video Send, Recorder, Monitor, Format Master and Plate have no independent replay image pass to specialize. Dedicated geometry, simulation and effects code remains unchanged. Timings for those nodes include their own processing where present in the examples. Improvements in a chain also reflect faster upstream modules.
- No separate measurements were made on integrated GPUs, macOS, older GL drivers or forced link failure.
