# Signal Cult for VCV Rack

**Modular synthesis for sound and vision.** Build a video synthesizer, design a musical instrument or let the two play each other. Signal Cult is a free, open-source plugin for VCV Rack 2.

Start in silence. Draw a shape with a distance field, color its edges and send it through rotating feedback. Each frame leaves a trace of the last. Now scan the trails with [Imprint](https://docs.signal-cult.works/audio/particles/#imprint) to trigger notes. Feed the sound into [Shader Rite Audio](https://docs.signal-cult.works/video/#ShaderRiteAudio) and use the spectrum to move the picture.

[Module index](https://docs.signal-cult.works/modules/) · [Explore video synthesis](https://docs.signal-cult.works/video-synthesis/) · [Technical specifications](https://docs.signal-cult.works/specifications/) · [Download the plugin](https://github.com/rewired/signal-cult-rack/releases/latest)

**[▶ Watch All Inside the Rack on YouTube](https://www.youtube.com/watch?v=B6nRM8fKE8o)** · Contains flashing images.

[![Play All Inside the Rack on YouTube](https://i.ytimg.com/vi/B6nRM8fKE8o/maxresdefault.jpg)](https://www.youtube.com/watch?v=B6nRM8fKE8o)

[All manuals and downloads](https://docs.signal-cult.works/) · [Audio](https://docs.signal-cult.works/audio/) · [Video](https://docs.signal-cult.works/video/) · [Link](https://docs.signal-cult.works/link/) · [Patchport](https://docs.signal-cult.works/patchport/) · [Patchport downloads](https://docs.signal-cult.works/patchport/download/)

[Download Signal Cult for Rack 2](https://github.com/rewired/signal-cult-rack/releases/latest) for Windows x64, Linux x64 or **macOS 11.0 Big Sur or later** (Intel or Apple Silicon). Install one `SignalCult` package for Audio, Video and Link. Each has its own manual and examples. [Patchport](patchport/) is an optional Windows VST3 host with its own [GitHub release](https://github.com/rewired/signal-cult-rack/releases/tag/patchport-v2.0.42).

**Video clips and export require separate tools.** Install both `ffmpeg` and `ffprobe` for full video support. Media uses `ffprobe` to read metadata and `ffmpeg` to decode video clips, clip audio and animated GIFs. Recorder uses `ffmpeg` for video export. You can generate visuals in Rack without either tool.

Signal Cult does not bundle these programs. Choose an FFmpeg build for your platform and the codecs you need. Available codecs and license terms vary by build. Follow the [installation guide for Windows, macOS and Linux](https://docs.signal-cult.works/video/#ffmpeg), run `ffmpeg -version` and `ffprobe -version` in a new terminal, then restart Rack.

## One video output, two signal paths

**Digital video** passes the native picture between compatible video modules. Patch Pattern directly to Monitor and leave the input on Auto to see the rings in full color.

**Analog video in Rack** uses ordinary Rack voltages. Branch that same output through a VCV low-pass filter to a second Monitor. The filter processes a brightness scan. Close the cutoff and the grayscale edges trail across the picture. Both paths work simultaneously without a converter.

The voltage scan carries 192 × 108 pixels over 16 channels or 48 × 27 in mono. A 4K render scales those pixels. PAL and NTSC simulation are separate effects on the digital path. [Compare both signal paths](https://docs.signal-cult.works/video/#analog-video).

## What you can patch

| Area | Capabilities |
|---|---|
| Live digital video | Up to **4K UHD (3840 × 2160) in real time**, depending on hardware, patch complexity and frame rate. Select preview and take rates independently from 12 to 60 fps. |
| Image precision | Native IMAGE cables carry RGBA with alpha. Internal render targets use 16 bits per channel, normalized or floating point depending on the operation. Source and export precision can differ. |
| Frame history | [Time Field](https://docs.signal-cult.works/video/#TimeField) stores up to 64 frames for per-pixel time maps, slit scans, RGB offsets, interpolation, freeze and feedback. Its 256 MiB budget allows up to four full-size UHD frames. Lower storage resolution extends the history within GPU limits. |
| Feedback and delay | Rotate and fade the previous frame with Feedback or clock a 64-stage packet delay with Bucket Rot. |
| Media files | Play video, GIF, raster and SVG files with CV transport. Media outputs stereo and up to eight polyphonic audio channels. |
| Offline rendering | Record a performance and render it at **1080p or 4K UHD**. Choose FFV1, HEVC, ProRes or VP9. Selected formats support alpha. |
| Video synthesis | Combine signed distance fields, vector graphics, reaction diffusion, fractals and animated GLB models. Process color, masks and feedback independently. |
| Analog simulation | Simulate PAL and NTSC composite video, chroma delay, interference, phosphor masks and CRT signal damage. |
| Signal damage | Add carrier instability and afterglow with Broken FM. Tear the picture with Raster Rupture or spread damage through Grid Rot. |
| Custom shaders | Write Shadertoy-compatible GLSL with four feedback buffers, four video channels, eight CV controls and live reload. |
| Audio | Sequence eight tracks with Drift, play spectral chords with Overchoir and morph between Filter Rite models. Scan video as audio or CV with Luma Probe. |
| Performance | Recall visual settings with Scenes. Share video via Spout (Windows), Syphon (macOS) or PipeWire (Linux). Exchange polyphonic control signals over LAN with Link. |

Try [a first video patch](https://docs.signal-cult.works/video/#rings), [an eight-track sequence](https://docs.signal-cult.works/audio/drift/) or [a fractal performance driven by a kick drum](https://docs.signal-cult.works/video/#labyrinth).

## Repository guide

| Work | Directory |
|---|---|
| Rack build and VCV Library | Repository root |
| Audio, Video, network modules | [audio](audio/), [video](video/), [link](link/) |
| Common UI and manual engine | [shared/kit](shared/kit/) |
| Landing page | [shared](shared/) |
| VST3 host for Windows | [patchport](patchport/) |

Project guide · [English](docs/PROJECT.md) · [Deutsch](docs/PROJECT.de.md)

## What's new in 2.4.0

Open **Nine Lives** and start Drift to hear the kick, snare and hi-hat change across four bars. Each drum voice switches between three models on a trigger. The Analog Suite adds four stereo effects, a bass voice, a pitch tracker and a CV processor for glide and accents.

Use **Scan** to turn a vector shape into an oscillator. Patch its X and Y outputs into **AS-01** to see the path you hear. [See the new modules and migration notes for early test patches](CHANGELOG.md#240).

## What's new in 2.3.3

**Breaking change — Rift is now Strange Pact.** Rack cannot automatically restore modules saved as `Rift`. Back up your patches before upgrading. Record the settings and wiring in 2.3.2, then add Strange Pact and reconnect it in a copy of each patch. [Migration steps and fixes](CHANGELOG.md#233)

Panel footers have consistent spacing, and all three Plate accents glow softly in a dim rack. This release also fixes gate resets, reverse playback in Score and the first frame of offline video exports.

## What's new in 2.3.2

Undo and redo blend mode changes in **Blend+** using Rack's usual shortcuts. [Video fix for #3](https://github.com/rewired/signal-cult-rack/issues/3)

## What's new in 2.3.1

Revenant handles reverse playback at the buffer boundary, Tension keeps its damping time consistent across sample rates and gearbox silences its outputs on bypass. See the [Audio fixes](CHANGELOG.md) for changes to rotor and both Cathode modules.

## What's new in 2.3.0

Signal Cult reaches 100 modules. Explore three-spring reverb with Tension, granular feedback with Revenant and tube circuits with Cold Cathode, Cathode Overdrive and Hot Cathode. Drive sound and shaders from rotor and gearbox. The [Audio examples](audio/examples/) include fourteen new patches and listening guides.

Connect a scope or filter to video, or feed an oscillator into a video input. Read [Analog video over Rack cables](https://docs.signal-cult.works/video/#analog-video) for signal levels, scanning and feedback. Render older Luma Drive takes with the original build before switching versions.

## What's new in 2.2.3

Play spectral chords with Overchoir, couple two oscillators in Strange Pact or turn video into notes with Particles. Preview Filter Rite models on the incoming signal, pair AMP with CONE and record stereo loops with Tape. Pitch Halo visualizes notes and Shader Rite Audio feeds audio analysis to shaders.

## What's new in 2.2.2

[Drift](https://docs.signal-cult.works/audio/drift/) now spans 68 HP and adds dedicated polyphonic outputs. Allow 18 HP more per instance. Move individual EOS cables to the optional Drift Out Poly expander and split the channels as needed. Drift In Poly adds eight assignable input buses. New Video modules can default to 0–10 V or ±5 V for direct CV.

## What's new in 2.2.1

Browse 81 models and sequence transitions in [Filter Rite](https://docs.signal-cult.works/audio/filtercult/#tour). Use [Score](https://docs.signal-cult.works/audio/score/#score) with its two expanders and share grouped meters with [Drift](https://docs.signal-cult.works/audio/drift/). Back up beta patches before upgrading. Six module IDs have changed.

Read the [changelog](CHANGELOG.md) for new features, fixes and compatibility notes.

The [2.2.0 guide](docs/2.2.0.md) walks through Scenes and Link setup. The [root manifest](plugin.json) lists 100 modules across Audio (24), Video (72) and Link (4), including the three plates. It also sets the package version. Use the commit hash to identify a development build.

- **Scenes** stores and recalls visual settings. Try the [three guided patches](docs/scenes/TUTORIAL.md) to switch pictures from Drift, change Drift banks from Scenes or fade between layers with Blend+. Scenes + 8 and Scenes + 16 add more pads.
- **Link** works on a private LAN from Rack. For Internet sessions, build and run the [optional desktop bridge](link/internet/README.md) on both computers. It carries control signals over WebRTC or direct TCP. Audio, video and Ableton Link clock sync stay local.

## Opening patches from earlier betas

Install one `SignalCult` package for your Rack platform. The combined plugin ID changes from `SignalCultRack` to `SignalCult`. Model IDs stay the same. Use the examples and manuals from the same build.

An early Video beta also used `SignalCult`. Keep that installation in a separate Rack profile. Rack can match the old ID and model name even when the saved state is incompatible. Do not run the old Video migration tool on new files. There are no aliases or automatic conversions. Open older work in its original environment and rebuild it in a new file with the current modules. Record new takes for offline replay. Older personal patches, presets and takes may require rebuilding. Keep backups and an earlier setup for those projects. Avoid saving patches with missing modules over the originals. The three plates use `Plate4P`, `Plate8P` and `Plate2P`.

## Build

Use the Rack 2.6.6 SDK, a C++20 compiler, GNU Make, Python 3.9+, curl, jq, tar, unzip and zstd. Use MinGW64 on Windows. The Video and Link dependency targets prepare platform libraries. Native Linux builds need the PipeWire, EGL and GBM development headers.

```sh
git submodule update --init --recursive
export RACK_DIR=/absolute/path/to/Rack-SDK
python3 assemble.py check
make dep
make -j3 dist
python3 verify.py dist/*.vcvplugin
python3 shared/kit/check_licenses.py dist/*.vcvplugin
```

Local and CI package builds treat compiler warnings in Signal Cult sources and Shared Kit headers as errors. The [compiler rules](shared/kit/mk/compiler-warnings.mk) keep SDK headers on system include paths and track them for incremental builds. The [Video Makefile](video/Makefile) limits exceptions to third-party code. To review warnings from those translation units, run `make -j3 SC_VENDOR_WARNINGS=1 dist` in a fresh build tree. External headers still use system include paths.

The root manifest is required before Make starts. After changing a component manifest, run `python3 assemble.py manifest` and review the diff. Component manifests supply model metadata for development. Build manuals locally as described below. Pass the three resulting example ZIPs to `verify.py` alongside the package to check the actual downloads.

For instrumented Windows tests, run the PowerShell scripts in `video/tests` and `video/tools` with MinGW, MSYS2 Make, cygpath and Python 3.9+ on PATH. The Take Lab, graph and performance targets link the combined plugin with a test-only Video registration unit. Use a fresh test profile for each job. Never package these DLLs.

For a Windows registration check, put the matching Rack installation on PATH and compile the test against the SDK. Run from a MinGW64 shell after building the package.

```sh
g++ -std=c++17 -I"$RACK_DIR/include" -I"$RACK_DIR/dep/include" tests/registry.cpp -L"$RACK_DIR" -lRack -o build/registry.exe
build/registry.exe "$(cygpath -aw dist/SignalCult/plugin.dll)" $(jq -r '.modules[].slug' plugin.json | tr -d '\r')
```

This checks DLL registration only. Before release, load the package in a clean Rack profile, test every example with the required third-party modules, and verify panel rendering, transport, Plate navigation, GLUE labels, GOTO shortcuts, LAN communication and save/reload on the target systems.

## Local manuals

Install Git LFS, Python 3.10+ with Pillow, FFmpeg, a GNU C++20 compiler, Node.js, Playwright and a Chromium browser. From the root run the following locally. Set NODE_PATH for an external Playwright installation. Set BROWSER_EXE to the Chrome or Edge executable when using playwright-core.

~~~sh
git lfs pull
python3 tools/local_manuals.py --check
~~~

Pass one or more names to limit the run, for example `python3 tools/local_manuals.py --check link patchport`. Each product writes its own _site and offline HTML. The shared target builds the landing page. GitHub Actions only tests software. Existing public URLs and historical downloads remain available. No website is published by these commands.

For the [combined local Pages preview and deployment simulation](tools/PAGES.md), run `python tools/pages.py build`, then `python tools/pages.py preview`. Use `python tools/pages.py check` and `python tools/pages.py publish --dry-run` to verify the complete static payload.

## Source and distribution

Use one branch per change, including the shared kit and affected components. Only Ableton Link and its external dependencies need recursive submodule checkout. Build the combined package from this directory. For the independent host follow [Patchport build instructions](patchport/README.md) from patchport/. Keep vX.Y.Z tags for SignalCult and patchport-vX.Y.Z for Patchport. Select releases by product and tag. See [NOTICES.md](NOTICES.md) and [LICENSE](LICENSE).
