# Particles

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

## Rack studies

[Ringfall](examples/Ringfall.md) scans a moving pattern. [Residual Memory 01](examples/Residual%20Memory%2001.md) turns Strange Pact contacts into bells, reads the trails for timbre and cuts the echoes on separation.

## Embedding

Include `particles/engine.hpp` from the repository root or add the particles directory with CMake and link the interface target `signal_cult_particles`. The C++17 core depends only on the standard library. The optional `particles/controls.hpp` describes normalized defaults, labels and choice order. Load that metadata on the setup thread.

Create one processor per instance before playback. Allocate Decay and Corrupt on the heap because their fixed histories need 4 MiB and 2 MiB respectively. Call process once per sample in chronological order. Pass the sample period in seconds, eight finite controls in [0,1] and zero-based mode indices. Apply automation at its sample offset. Keep each processor alive across host blocks. Treat external trigger arguments as edges and freeze as a sustained level. Audio uses normalized floats, pitch uses octaves relative to middle C. Reset the memory processors on sample rate changes. Resets invalidate history in constant time.

Imprint reads normalized, tightly packed luminance in top-to-bottom order. The optional previous image must have the same size. Supply null on disconnect. Corrupt exposes the fault gate and a separate image blanking decision. The host chooses how to render black. No graphics context is required for either processor.

The Rack adapter in `video/src/particles.hpp` owns voltage conversion, Schmitt gates, controls, displays and image transfer. The combined build registers all four models and reads their manifest entries from `particles/rack.json`. Base parameters occupy IDs 0–7, signed Influence uses 8–15 and the two selectors use 16 and 17. External audio at ±5 V maps to ±1. The scanner samples a 128 × 32 raster on the graphics thread and hands it to audio through LatestFrame. The audio thread never waits for a texture. A new graph generation invalidates stale images. Repeated reads at the same project time reuse the scan. Live input still requires a Rack graphics context. Recorded take parity for the input images and event gates remains unverified.

## Local checks

From the repository root run

```sh
cmake -S particles -B build/core
cmake --build build/core
ctest --test-dir build/core --output-on-failure
python assemble.py check
python tools/local_manuals.py --check --full particles
```

The guide is written to `build/Particles.html`. Build the combined Windows plugin and the `video/build/vector-probe.dll` target before running `video/tests/particles_rack.ps1`. Its private Rack profile captures both themes and checks the incoming image, geometry and parameter count. Inspect the eight PNGs before refreshing the manual captures.

The Windows development build was checked in Rack 2.6.6 in Light and Dark with ten signal connections. The standalone tests cover 44.1, 48 and 96 kHz, image changes, deterministic synthesis, stereo history, dropout gating and reset. Other platforms, DAW adapters, interactive drag tests and end-to-end live versus take export comparisons remain unverified.
