# Scenes acceptance checks

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Starter patches and tutorial](TUTORIAL.md)

Checked on 2026-12-24 for the 2.2.0 integration. The Scenes branch is merged. This replaces the earlier pre-merge checklist.

## Results

| Check | Result |
| --- | --- |
| Engine and persistence | 54 checks passed with Rack Free 2.6.6 on Windows x64. The same 54 passed under Linux x64 AddressSanitizer with leak detection, including deleting a target during a fade and reconnecting a 16-channel expander. |
| Drift timing | 17 assertions passed. The common-clock sweep matched on all 800 requests for each grid and all 800 resets. See the timing boundary below. |
| Learn and recall | The real Blend+ panel learned layer mute, solo, mode, destination and opacity one at a time. Two stored pads restored all five parameters across repeated switches. |
| Preview | Hovering over Screen originally obscured the mute value with the destination label. Rechecked the corrected overlay in both Light and Dark at 100% and in the overview. The value points back to its control. [Rack capture](../../video/docs/live/Scenes-Blend.png) |
| Recorder | On Windows with a GeForce RTX 2070, all eight live RGBA frames matched widget-free replay exactly at 64 × 32, 24 fps and 48 kHz. The two mixes produced distinct images. This checks captured parameter recall through the take pipeline. It does not measure video encoder quality. |
| Patches | Opened three public files, three personal files and three actual offline manual downloads with PackOne 2.7.0. All opened stopped on pad 1. RUN started Drift, RST reached both modules, and all 36 keyboard jumps ended within one Rack pixel of their targets. Restored labels matched the saved text, targets, geometry and colors. Each public Audio 2 had no selected device. Personal copies retained the configured 48 kHz stereo device. |

## Timing boundary

When Drift provides the clock, Scenes receives its pulse one sample later. The sweep matched 3,199 of 3,200 requests and 3,196 of 3,200 resets. The boundary cases are explicitly tested in [scenes_sync.cpp](../../audio/tests/scenes_sync.cpp). For precise shared timing, use one external clock and reset for both modules. Queue a change before the desired beat. The starter patches use the smaller Drift-led setup.

## Repeat the checks

1. Build the combined plugin and run `python assemble.py check` and `python verify.py`. Use Rack Free 2.6.6 with the matching SDK. Follow [the native test setup](../../audio/tests/README.md) to compile `video/tests/scenes.cpp` and `audio/tests/scenes_sync.cpp` from their respective component directories. On Linux, add `-fsanitize=address -g -O1` to the Scenes compile and link and run with `ASAN_OPTIONS=detect_leaks=1`.
2. From the repository root, run `video/tests/run_performance.ps1 -Sdk <Rack-SDK> -LegacyVideo` with MinGW, MSYS2, Python and FFmpeg on PATH. Require the Scenes Blend+ line and the final legacy regression pass. The fixture captures two Color Sources through Blend+, removes the live modules and compares the recorded frames with the original pixels.
3. Run `python docs/scenes/generate.py` and then `python docs/scenes/generate.py --personal-stage build/sc-personal`. Keep that staging directory out of distribution. Rebuild and verify the site and offline manual with `python tools/local_manuals.py --check --combined video`. The browser tests compare each downloaded patch byte for byte with the public source.
4. Follow the [tutorial](TUTORIAL.md) in Rack. Verify all four shortcuts after the window initializes. For Track to Picture, watch at least 16 seconds and require both pads 1 and 2. For Picture to Track, pad 2 must deliver 1.875 V and change the second Drift track rate to ×2 on the next bar. For Blend+, require Screen and Group A. Check the actual overlay in both themes.

Run release checks again against the final packaged plugin and extracted archives. macOS and other GPU configurations were outside this local test pass.
