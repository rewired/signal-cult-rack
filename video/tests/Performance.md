# Signal Cult Video performance checks

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/)

## Reproduce an export comparison

Use PowerShell 7 with the Rack SDK, MinGW, FFmpeg and ffprobe on PATH. The test copies PackOne and the Inklen key from the local Rack profile. Use a short Recorder take with the current plugin ID and accessible media. The host opens Format Master.vcv in an isolated profile under build. It never replaces an installed plugin.

```powershell
./tests/run_performance.ps1 -Sdk $sdk -Take $take -Mode 1080p -Reference $previousRender
./tests/run_performance.ps1 -Sdk $sdk -Take $take -Mode 4k
./tests/run_performance.ps1 -Sdk $sdk -Take $take -Mode alpha
```

The optional reference must be the same take, format, dimensions and bit depth. Compare decoded video and audio separately. The test measures the export from take loading through final mux. It excludes Rack startup and the additional GPU tests. A tight polling loop drives the test, so Rack's normal UI refresh rate can affect interactive export times differently. Run each case several times with the same GPU load before drawing performance conclusions.

The host checks program sharing and lifetime, specialized shader output, both scan accumulation modes, asynchronous row readback, nested timestamps, native 8-bit and 10-bit BT.709 planes, retained decoder frames, static cache invalidation, texture accounting, history expiry and cancellation. The shader checks use small generated inputs. They do not cover every parameter combination or graphics driver.

## Mixed working resolutions and cable changes

The test renders two Fast Blur instances at Quarter and Half resolution and two Filter instances with different input dimensions. After one warm-up frame, 30 more frames must complete without allocating a render target. Equal-size passes can share storage, but the two sides of a blur pass must use distinct textures. Releasing the last owner must return the tracked byte count to its starting value.

In the isolated Rack profile, the test disconnects the Monitor input, reads it 30 times and reconnects the original source. The empty input should require only one cable search. The reconnected source must appear on the next read. The test also checks that Scatter and Vector Scope instances share their respective shader programs.

The export test requires mapped readback for every frame on the test GPU. The media tests require persistent buffer storage. They check RGB pipe output against a CPU frame, retain references across buffer teardown, force a seventh simultaneous CPU frame and check the six-byte RGB48 layout of an opaque 1080p frame. Synthetic P010 and planar 10-bit test images must match after conversion. The automation test checks the initial state, a one-sample pulse and its return to zero in vector and tail positions.

## Compare live patches

Start with Format Master.vcv for preview cadence, Broken FM.vcv for scanning, Grid Rot.vcv for history and Raster Loop.vcv for signal timing. Enable GPU profiling in Format Master and reopen the menu after playback settles. Measure at the same canvas size and project rate. Check the slowest frame intervals as well as mean timing. Per-node times exclude nested renders in the first column and include them in the second. GPU timestamps can include idle time. Target memory counts render textures and Grid Rot history. It excludes driver overhead, shader binaries, staging buffers and external textures.

Specialization and paired scans are session switches. Compare one option at a time. Half-size canvas changes live resolution and can reset size-dependent history. Async readback in Video to Signal can delay modulation. Native BT.709 input defaults to automatic selection. Disable it for RGB comparisons because GPU chroma interpolation can differ from FFmpeg. Existing takes use the original RGB decode unless they explicitly recorded native planes. Keep the direct path for timing comparisons and verify exported media separately.

## Loop and decoder checks

Build tests/media_loop.cpp with src/media_decode.cpp and src/media_ffmpeg.cpp, the src and Rack SDK include paths and the Rack, COM, WIC and Media Foundation libraries from tests/run_performance.ps1. Pass a five-second UHD 30 fps HEVC Main 10 file tagged limited BT.709 with left chroma and 48 kHz stereo. Run tests/media_reverse.cpp separately on a clip of at least nine seconds.

The loop test exercises free, trimmed, simulated timed playheads, decoder thread options, hardware preference and ping-pong. It checks loop preparation and polls audio at 48 kHz in 256-sample blocks. The reported seam is the observed interval between the last and first picture. Missing samples measure ClipAudio availability. Measure device underruns separately on the intended audio interface. Use real camera material before choosing a fixed decoder limit.
