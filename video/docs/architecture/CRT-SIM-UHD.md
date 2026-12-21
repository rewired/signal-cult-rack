# CRT SIM at 3840 × 2160

Baseline `d63b6af` and the revised shader on a GeForce RTX 2070, OpenGL 4.6, driver 610.88. Isolated Windows Rack host, 24 project fps, no 3D workloads. Both versions use one fullscreen draw and the same RGBA16 target. There are no additional textures, caches or history buffers.

## Timing

Median milliseconds per frame. Draw measures the single CRT SIM pass. Self subtracts direct upstream render requests from the module interval. Graph sums root requests before encoding. Do not add these nested intervals.

| Example | Mode | Draw before | Draw after | Self before | Self after | Graph before | Graph after |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| CRT SIM | Live | 3.179 | 2.998 | 3.181 | 3.000 | 3.493 | 3.312 |
| CRT SIM | Paired replay | 2.985 | 2.791 | 2.987 | 2.794 | 3.287 | 3.095 |
| Signal Cult - Feedback | Live | 3.276 | 2.783 | 3.277 | 2.785 | 12.232 | 11.693 |
| Signal Cult - Feedback | Paired replay | 3.307 | 2.826 | 3.310 | 2.829 | 12.362 | 11.853 |

Live uses A B B A order. Each run compares the first 12 images per monitor and times the following 16 without readback. The table shows the median of two run medians. Paired replay alternates which of two independent panel-free exports renders first for each identical frame of a 16-frame take. It measures the final 12 frames and compares all 16 before encoding. GPU clocks were not locked. The paired comparison is less sensitive to clock changes than separate live runs.

The [previous profile](UHD-CACHE-PROFILE.md) found a higher mean CRT SIM self time inside Feedback. Its first five measured frames were around 3.30 ms and the last seven around 2.50 ms (median 2.502 ms, mean 2.831 ms). The shader itself had not changed between Phase 4 and that run. Those traces do not establish the cause of the timing shift.

## Diagnostic draws

The signal path, reception noise, phosphor mask and bloom are all inside one shader. Separate diagnostic live runs disable selected uniforms on the revised shader. These are whole draw times in ms. The final unmodified run is a control. The differences are neither independent costs nor additive. Feedback already has noise disabled. CRT SIM already has chroma bleed and delay disabled.

| Patch | Bloom and tube glow off | Noise off | Chroma bleed and delay off | Unmodified |
| --- | ---: | ---: | ---: | ---: |
| CRT SIM | 1.740 | 1.327 | 2.207 | 2.206 |
| Signal Cult - Feedback | 1.069 | 2.117 | 1.473 | 2.506 |

## Implementation and parity

- Reuse the center sample for signal processing and the three glow kernels. Avoid duplicate samples at zero chroma delay and zero convergence. Bypass inactive bloom and skip the two wide radii at zero spread. Split view reuses the dry sample.
- Reception noise evaluated at integral raster rows uses two horizontal hashes. The discarded row had zero interpolation weight. Continuous fields retain bilinear interpolation.
- An experimental shader compiled without the optional pixel grid changed individual 16-bit components in both examples. It was discarded. The final implementation keeps a single shader and the original parameter and take formats.
- The controlled Pattern to CRT SIM test varies mask and noise modes, chroma settings, convergence, split, output mix, monochrome, bloom, tube and grid activation. Both shader versions match live and panel-free replay at 64 × 32 for 24 frames and at UHD for eight frames. Corresponding float RGBA readbacks also match across versions.
- The two example runs compare normalized RGBA16 without tolerance. Both optimized live runs match baseline for the first 12 frames on every monitor. All 16 frames of each replay match the reference before encoding. The live and replay example comparisons use their respective baselines. Only the controlled fixture compares identical live and replay inputs directly.
- The revised CRT SIM self interval is shorter in 11 of 12 measured pairs for CRT SIM and all 12 for Feedback. This is a short test on one GPU and driver. No claim is made about other devices.
