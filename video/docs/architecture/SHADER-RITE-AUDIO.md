# Shader Rite Audio

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Video manual](https://docs.signal-cult.works/video/#ShaderRiteAudio)

The audio module sends the current stereo pair and six digital inputs to the host on its right. Rack flips the message after each sample. The host checks the source module ID and previous engine frame before reading it. A missing, bypassed or stale sender clears history. The four CV banks still start at the host's right edge.

Recorder stores connected inputs in the existing sample lanes and the left-hand connection in the expander list. Replay uses the same one-sample delay. The CV initialisation loop skips this link so that it cannot advance the host multiple times on frame zero.

## Timing and storage

- The audio thread owns a fixed ring of 262144 atomic words. Each word stores a sequence tag and two signed 16-bit samples. ±5 V maps to ±32767. The capture clock snapshots the cursor, gate envelopes, beat and BPM. A reader that detects an overwritten slot discards the frame and logs a warning.
- The renderer reads the latest 1024 samples, computes stereo peaks and RMS over 2048 samples, and runs Rack's real FFT with a periodic Hann window. A separate row stores 1024 pairs of peak magnitudes over the last second, capped at 192000 samples. The GPU uses a 1024 × 3 RGBA16F texture on unit 7. A second draw never advances sample history.
- RST and sample-rate changes start fresh history. HOLD freezes sampling and excludes the partial clock interval after release from tempo estimation. Resizing changes the display only. Gaps between render requests discard no audio within the retained window. An independent playback instance starts empty.
- Telemetry is an original GLSL implementation. Its eight tilted rings use orthographic projection and per-pixel depth selection. No third-party shader code or assets are included.

## Verification

Run the existing `test-shader-rite` target for preset and file round trips. For the analyser on Windows, set RACK_DIR to the SDK, put the matching Rack runtime DLLs on PATH and run from the repository root with MinGW in PowerShell.

```powershell
g++ -std=c++17 -march=nehalem -D_USE_MATH_DEFINES -Ishared/kit/cpp/include "-I$env:RACK_DIR/include" "-I$env:RACK_DIR/dep/include" video/tests/rite_analysis.cpp "-L$env:RACK_DIR" -lRack -lopengl32 -o video/build/rite-analysis.exe
./video/build/rite-analysis.exe
```

The Windows x64 test compared repeated reads with an independent sample replay, checked a bin-centred 750 Hz sine at 48 kHz, a single-sample gate, tempo across HOLD, reset and ring wrap. Both GLSL 1.20 and 1.30 paths rendered on an RTX 2070. A separate Rack test host used four CV banks, injected +3 V and −1 V, and measured 6 V and 2 V at the first two unipolar outputs. Disconnect, mono reconnect, bypass and transport were exercised. Light and Dark panels were captured in Rack. Full Recorder file round trips, other GPUs and non-Windows hosts remain unverified.
