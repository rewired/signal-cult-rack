# Verification

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Run `make test-drift RACK_DIR=/path/to/Rack-SDK` in audio/ for the DSP, transport and Scenes checks. These tests run without a window or audio device. On Windows, put Rack Free on PATH as the SDK supplies only an import library. On macOS and Linux, set `RACK_RUNTIME` to the directory containing the matching libRack.dylib or libRack.so. CI builds the test binaries on Windows and runs them against Rack Free on Linux and both macOS architectures. Use clang-format 19.1.7 with the repository configuration for files under `src/drift`.

Run from the audio directory in MSYS2 MinGW64 with RACK_DIR set to Rack SDK 2.6.6. Set RACK_HOME to the Rack Free 2.6.6 application directory. Use an isolated test directory with the freshly built SignalCult folder, Inklen-CableColourKey, MindMeldModular, Stoermelder-P1, Fundamental, Valley, Atomic, VultModulesFree, SurgeXTRack and PUNOVintage under its plugins/ directory. The test host uses Rack developer mode.

```sh
mkdir -p build/profile/plugins
make -C .. dist
cp -r ../dist/SignalCult build/profile/plugins/
export PATH="$RACK_HOME:$PATH"
compile_test() {
  g++ -D_USE_MATH_DEFINES -std=c++17 -O2 -I../shared/kit/cpp/include -I"$RACK_DIR/include" -I"$RACK_DIR/dep/include" -L"$RACK_DIR" "$@" -lRack
}
compile_test tests/relay.cpp -o build/mixdown.exe
build/mixdown.exe "$RACK_HOME" "$PWD/build/profile" "$PWD/examples/Drift - Velvet Relay.vcv" 20
make test-drift RACK_DIR="$RACK_DIR"
compile_test -DDRIFT_UI_TEST tests/render.cpp -o build/ui.exe
build/ui.exe "$RACK_HOME" "$PWD/build/profile" "$PWD/tests/wired.vcv"
compile_test -DDRIFT_PATCH_TEST tests/render.cpp -o build/rackcheck.exe
build/rackcheck.exe "$RACK_HOME" "$PWD/build/profile" "$PWD"/examples/*.vcv "$PWD"/examples/filtercult/*.vcv "$PWD/tests/wired.vcv" "$PWD/docs/drift/lab-template.vcv"
```

The Velvet Relay probe writes 48 kHz stereo float samples to `build/relay.f32` and checks parameter mapping, chord reconnection and state restore. The legacy fixture exercises the 2.0.0.1 manifest and cable layout. The UI probe logs individual checks. The patch probe requires all modules and cables and checks save/reset/restore for every Drift instance. Run on a desktop with working OpenGL.

The scenes_sync program wires Drift to the Scenes timing core and compares the sample at which each changes scene. It needs no window or profile.

For the manual, install Node.js and Playwright with Chromium or set BROWSER_EXE to the browser executable. Run `make manual` then `node docs/check.cjs`. Set MANUAL_URL to the deployed Drift manual URL (drift/), including its trailing slash, to test the online edition. The online server must support byte ranges for FLAC seeking.

## Filter Rite and the combined plugin

Use the same Rack SDK, profile and RACK_HOME as above. Add MindMeld Modular to the test profile for PatchMaster in the two filter examples. Run from the audio directory.

```sh
make test-filtercult RACK_DIR="$RACK_DIR"
compile_test -std=gnu++20 -fno-char8_t tests/filtercult/host.cpp -o build/fc-host.exe
build/fc-host.exe "$RACK_HOME" "$PWD/build/profile"
for patch in "$PWD"/examples/filtercult/*.vcv; do
  build/fc-host.exe "$RACK_HOME" "$PWD/build/profile" "$patch" || exit 1
done
node docs/filtercult/check.cjs
```

The headless `test-filtercult` target runs check, extended, sum, dsp_verify and regression using the same Rack runtime settings as Drift. Windows CI builds these binaries. Linux and macOS CI run them against Rack Free. The regression suite checks Classic filter stability and fixed responses, stereo coefficient sharing, gate edges, bypass, reset, analyzer history and concurrent UI snapshots.

The host resolves both models from the SignalCult plugin. For patch tests it replaces Audio 2 with a passive stereo tap, checks stopped startup, starts playback, checks both channels and the chord pitches, then exercises RST and stops playback. Hardware playback is outside this test.

Use `make site` to build both online manuals. The root lists both modules. Drift uses drift/ and Filter Rite uses filtercult/. Old root fragments redirect to Drift. The filter renderer needs a C++20 compiler. The offline checks use the HTML files from `make manual`.
