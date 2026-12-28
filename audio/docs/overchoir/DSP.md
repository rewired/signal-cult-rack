# Overchoir DSP notes

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Engine](../../src/overchoir/engine.hpp) · [Benchmark](../../tests/overchoir_bench.cpp)

## Signal path

The musical prompt from [Enord](https://5450906967135.gumroad.com/l/enord) was to sustain the character of a short recording. Overchoir maps log-spaced analysis bands to partial indices. The fundamental is under pitch CV control. It does not estimate the source pitch or preserve the original frequencies. A 1 kHz input mainly excites partial 17, so use a low root to hear it. This is a timbral mapping, with no sample playback or inverse transform.

At 100 frames per second the circular memory holds 401 frames including both ends of a four-second interval. The 24 magnitudes per frame cost 38,496 bytes. HOLD pauses the writer. Scan selects a delay and Shear adds a linear slope across bands. Interpolation and gain smoothing allow continuous reads. A ramp moving from four seconds to zero over 40 seconds traverses a held capture at one tenth speed. Positive Shear makes high bands read earlier material.

Bend spreads upper frequencies according to a stiff-string curve. Beat detunes the channels in opposite directions. No oscillator restarts on a pitch change. At high pitches some source bands become inaudible as their mapped partials approach Nyquist. The guard fades stationary partials from 42% to 47% of the sample rate. Abrupt modulation can still create sidebands.

## Body, Material and Weave

The first five base parameters and their five Influence parameters keep IDs 0–9. Body, Material and Weave use 10–12 with Influence at 13–15. The first eight inputs are unchanged. The new CV inputs occupy 8–10. All three default to zero. The 28 HP panel needs 8 HP more space than the previous development build.

Body blends the internal spectrum with three fixed-frequency resonances. Scan interpolates five sets of formant centres. Shear offsets that position by partial index. With external audio the same formants weight the band magnitudes instead of adding a synthetic excitation. The display plots the formant profile before material weighting and normalization.

Material linearly interpolates frequency ratios and gains between adjacent tables or formulae. The six modal families are stylizations. They do not model transient excitation, damping or a physical instrument. Bend applies dispersion after the interpolation. Phase continues across all transitions.

Weave works on normalized amplitude targets before gain smoothing. For each upper rank, a voice contributes its squared target times its depth to a common pool. Redistribution weights that contribution by a periodic preference based on channel index, Scan and Shear. A silent channel cannot receive energy. Matching participation depths conserve power across voices unless the per-partial gain cap of 2 intervenes. For a single participant, the preference directly shapes the partials. The ratio between the second strongest and strongest depth blends these behaviours continuously. The fundamental is never pooled.

All voices update synchronously every 16 samples. Redistribution takes two linear passes over participating voices. Material tables are reused while unchanged. Internal voices also cache static tuning and amplitudes. The UI reads a snapshot of the 24 smoothed amplitudes per voice at up to 30 Hz. No additional spectral analysis is needed.

### Active modulation benchmark

Median ns per sample frame at 48 kHz on Windows x64, nine one-second passes after warmup. The sweep moves Scan and Material together over the full range with Body at 85%, Weave at 90% and Shear at +25%. All voices are included. Run the benchmark below to reproduce both neutral and active modes.

| Voices | Neutral internal | Sweep internal | Sweep mono input | Sweep separate inputs |
| --- | ---: | ---: | ---: | ---: |
| 1 | 51.71 | 97.58 | 119.21 | 116.24 |
| 4 | 199.45 | 359.50 | 397.40 | 444.26 |
| 16 | 771.55 | 1398.32 | 1509.92 | 1794.51 |

A separate [Rack process benchmark](../../tests/overchoir_rack_bench.cpp) drives all eight CV inputs and sweeps Material. It includes test signal generation, Rack parameter evaluation, gate processing, metering and snapshot publication. The harness acknowledges frames without drawing them. It excludes host scheduling, UI drawing and audio drivers. At 16 voices it measured 1632 ns internally, 1758 ns with mono input and 1994 ns with 16 audio channels. These are medians, not real-time deadlines. Compile like the Rack polyphony test with the same SDK and runtime, using this file as the source.

## Original engine measurements

Windows x64, MinGW GCC 10.2, 48 kHz, one warmup and nine timed passes of 480,000 samples per mode. Values are median nanoseconds per stereo sample. These numbers include synthesis and any active analysis. Rack, cables, parameter evaluation, UI and audio drivers are outside the measurement.

| Mode | First scalar layout | Contiguous arrays |
| --- | ---: | ---: |
| Internal spectrum | 246.38 | 54.05 |
| Live analysis | 268.14 | 77.48 |
| Held spectrum | 197.72 | 59.50 |

GCC reported 16-byte vectorization of both main loops. The internal mode also skips analysis. The initial prototype only served as a local baseline. To measure the current implementation from the repository root with the Windows x64 compiler, create build/ and run

```sh
g++ -std=c++17 -O3 -march=nehalem -funsafe-math-optimizations -fno-finite-math-only audio/tests/overchoir_bench.cpp -o build/overchoir-bench.exe
./build/overchoir-bench.exe
```

## Original polyphonic measurements

Overchoir runs up to 16 independent oscillator banks. Shared mono audio and a common HOLD gate use a single analysis pass. A polyphonic source or HOLD gate enables independent writers. A transition from a shared live source copies its history into the active lanes before the first independent write. This bounded copy can occur when changing cable widths and is outside the steady-state timing below. Histories are preallocated, using 615,936 bytes for 16 channels plus the UI snapshot.

The current benchmark times 48,000 sample frames per pass after one warm-up, with nine passes at each width. Median ns per frame includes every active voice. Same compiler and flags as above. The original single-voice baseline used longer passes. The host, gate processing, CV, meters and drawing are excluded.

| Voices | Internal | Mono input | Held | Separate inputs |
| ---: | ---: | ---: | ---: | ---: |
| 1 | 59.69 | 82.64 | 65.21 | 82.45 |
| 4 | 235.67 | 279.81 | 261.00 | 328.47 |
| 16 | 957.87 | 1071.45 | 1054.95 | 1335.98 |

The screen takes one detailed snapshot of voice 1. The root markers and stereo peaks cover the full bank.

## Display cost

The engine publishes at most 30 snapshots per second through a single lock-free slot. If the UI has not consumed the previous one, the producer skips the update. Each publication copies the history and the latest 256 stereo samples. A paired run with simulated consumption measured 75.07 ns/sample for the live engine and 77.66 ns/sample with metering and publication. This average excludes UI drawing and does not measure worst-case copy latency. No extra transform runs on the audio thread.

## Evidence and alternatives

- [Simper, optimized trapezoidal state-variable filter](https://www.cytomic.com/files/dsp/SvfLinearTrapOptimised.pdf) describes the two-integrator filter used as the analysis basis. The coefficient calculation runs only at sample-rate changes. [Surge QuadFilterUnit](https://github.com/surge-synthesizer/sst-filters/blob/main/include/sst/filters/QuadFilterUnit.h) is an open-source example of parallel filter state.
- [VCV Fundamental VCO](https://github.com/VCVRack/Fundamental/blob/v2/src/VCO.cpp) illustrates Rack SIMD and phase accumulation. Overchoir groups independent partials in contiguous arrays so the compiler can vectorize portable scalar loops.
- [Meine and Purnhagen, DAFx 2002](https://www.dafx.de/papers/DAFX02_Meine_Purnhagen_sine_synthesis_MPEG4.pdf) compare sinusoid generators using runtime and signal quality. [Plaits](https://github.com/pichenettes/eurorack/blob/master/plaits/dsp/oscillator/sine_oscillator.h) contains table and recursive alternatives. Before replacing the polynomial, compare residuals against double-precision sine during sweeps, sudden pitch steps and long low notes. A recursive oscillator needs special care when its coefficient changes.
- [SuperCollider PV_MagFreeze](https://doc.sccode.org/Classes/PV_MagFreeze.html) demonstrates a magnitude freeze in an FFT chain. At 48 kHz a 2048-point FFT has 23.44 Hz bin spacing while Overchoir's lowest two centres are 12.38 Hz apart. A 4096-sample window spans 85.3 ms. Bin spacing alone does not establish resolution. The running filter bank avoids a block transform and lets each band follow its own time scale.
- A multirate experiment could halve the rate for each lower octave with [half-band decimators such as liquid-dsp's](https://github.com/jgaeddert/liquid-dsp/blob/master/src/filter/src/resamp2.proto.c). Six groups of four would average 7.875 band updates per sample before decimation overhead. Measure end-to-end cost, alias rejection and alignment of impulses across octaves. The current live and held timings leave a small absolute budget for that added complexity.

The linked implementations are references. Overchoir adds no third-party DSP code or runtime dependency.
