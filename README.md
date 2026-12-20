# Signal Cult for VCV Rack

[All manuals and downloads](https://rewired.github.io/signal-cult-vcv/) · [Audio](https://rewired.github.io/signal-cult-audio-vcv/) · [Video](https://rewired.github.io/signal-cult-video-vcv/) · [Link](https://rewired.github.io/signal-cult-link-vcv/)

Signal Cult 2.1.0 combines 59 models in one Rack package. Audio, Video and Link retain their own source repositories, manuals and example collections. Patchport stays separate.

## Breaking beta change

Install one `SignalCultRack` package for your Rack platform. Use the examples produced from the matching component commits. Older personal patches, presets and takes may require rebuilding. Keep backups and an earlier setup for those projects. Avoid saving patches with missing modules over the originals. The three plates use `AudioPlate`, `VideoPlate` and `LinkPlate`.

## Build

Use the Rack 2.6.6 SDK, GNU Make, Python 3.9+, jq, tar and zstd. Use MinGW64 on Windows. The Video and Link dependency targets prepare platform libraries. Native Linux builds need the PipeWire, EGL and GBM development headers.

```sh
git submodule update --init --recursive
export RACK_DIR=/absolute/path/to/Rack-SDK
python3 assemble.py check
make dep
make -j3 dist
python3 verify.py dist/*.vcvplugin
```

The root manifest is required before Make starts. After changing a component manifest, run `python3 assemble.py manifest` and review the diff. Keep the root and component versions synchronized. Build manuals in their respective repositories. Fetch Video media with Git LFS before generating its manual. Pass the three resulting example ZIPs to `verify.py` alongside the package to check the actual downloads.

For a Windows registration check, put the matching Rack installation on PATH and compile the test against the SDK. Run from a MinGW64 shell after building the package.

```sh
g++ -std=c++17 -I"$RACK_DIR/include" -I"$RACK_DIR/dep/include" tests/registry.cpp -L"$RACK_DIR" -lRack -o build/registry.exe
build/registry.exe "$(cygpath -aw dist/SignalCultRack/plugin.dll)" $(jq -r '.modules[].slug' plugin.json)
```

This checks DLL registration only. Before release, load the package in a clean Rack profile, test every example with the required third-party modules, and verify panel rendering, transport, Plate navigation, GLUE labels, GOTO shortcuts, LAN communication and save/reload on the target systems.

## Source and distribution

Publish the shared kit revision first, then the three component revisions, then the integration commit. Verify recursive checkout from GitHub before submission. Each platform gets one package. The three manuals build independently. See [NOTICES.md](NOTICES.md) and [LICENSE](LICENSE).
