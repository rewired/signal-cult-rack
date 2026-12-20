# Signal Cult Video · 52 modules for video synthesis inside VCV Rack

**[Tidal Memory](docs/Tidal%20Memory.md) · 0.9.13** · Islands tracks connected regions in a growing Reaction Diffusion mask. Time Field delays each island’s color while Relief lifts the surface on every kick. Download the patch in all four chapters.

**[Molten Tide](docs/Molten%20Tide.md) · 0.9.12** · Relief lights video height maps and RGB normals. Send Reaction Diffusion OUT to HGT, then sweep AZIMUTH. OUT, NORM, DIFF, SPEC and SHADE are separate video outputs. Download the demo in the Relief and Reaction Diffusion chapters.

**[Cellular Current](docs/Cellular%20Current.md) · 0.9.11** · Reaction Diffusion grows seven starting patterns from procedural or external seeds. Flow Field generates vectors and reads gradients, contours and angle maps. Patch FLOW to Reaction Diffusion for advection or to Tile Sampler for orientation. Download the patch from either chapter in the visual manual.

**[Quarter Turn](docs/Quarter%20Turn.md) · 0.9.10** · [Video Quantizer](https://rewired.github.io/signal-cult-video-vcv/#VideoQuantizer) reduces RGB, luminance or a single channel to 2–64 levels. [Tile Sampler](https://rewired.github.io/signal-cult-video-vcv/#TileSampler) reads six maps per cell. For quarter turns, patch grayscale Noise through a four-step quantizer and connect LOW to ROT. Connect HIGH to SCL for four nonzero sizes.

[Plate](https://rewired.github.io/signal-cult-video-vcv/#Plate) · The new 8 HP Plate labels a row and previews a video signal. Connect IN at the bottom. Portrait and landscape frames share a fixed jack position. Double-click the picture for fullscreen.

[← Signal Cult · All manuals and downloads](https://rewired.github.io/signal-cult-vcv/)

**Test builds** · Open a successful [Rack plugin workflow](https://github.com/rewired/signal-cult-video-vcv/actions/workflows/plugin.yml) while signed in to GitHub. Under Artifacts, choose Windows x64, Linux x64, macOS Intel (`mac-x64`) or Apple Silicon (`mac-arm64`). Extract the ZIP and use the enclosed `.vcvplugin` with the matching Rack architecture. Artifacts expire after 14 days. The macOS binaries are ad hoc signed and have no Apple notarization. Install both `ffmpeg` and `ffprobe` for clips and recording. Rack searches absolute PATH entries, `/opt/homebrew/bin`, `/usr/local/bin` and `/usr/bin`. Use software decoding on macOS and Linux. Video Send and Video Receive use Spout on Windows, Syphon in native macOS builds and PipeWire on Linux.

**Upgrading older patches?** Audio 0.0.9 and Video 0.9.1 change the plugin IDs. Back up your files, install both new plugins for mixed patches and use [the offline migration tool](docs/Signal%20Cult%20Migration.html) from the extracted Patches ZIP. [Migration steps](CHANGELOG.md).

**Generate music and visuals in real time in the same VCV Rack patch.** Use a kick drum to open a mask, send a waveform to a vector scope or feed the last frame back into the next one.

**[Download](https://github.com/rewired/signal-cult-video-vcv/releases/latest)** · [Visual manual](https://rewired.github.io/signal-cult-video-vcv/) · [Deutsch](README.de.md)

> **Open beta · Windows x64 release** · **Transparency** — This plugin was coded with AI assistance.

**[Theia Bridge](https://rewired.github.io/signal-cult-video-vcv/#Splice) is experimental.** Tested with Theia 2.0.0 and 2.1.0. The bridge checks each direction separately. Other versions are untested and changes to display internals can crash Rack. Save a copy before trying [Tape Loop](docs/Tape%20Loop.vcv). Live preview only.

**PipeWire for Linux** · Connect a purple output to Video Send and give the source a unique name. In Video Receive, select that source and patch OUT to Monitor. Use a running PipeWire session with a session manager such as WirePlumber. The status shows DMA-BUF on compatible EGL contexts and SHM for the shared-memory fallback, including GLX. Both modes use packed BGRA with alpha. See [Linux setup and tests](tests/VideoSharing.md#linux-pipewire).

**Syphon for macOS** · In native Intel and Apple Silicon packages, connect a video output to Video Send and select its name in a Syphon client. In Video Receive, select a running Syphon server and patch OUT to Monitor. Active sender picks the first available server and stays with it until it disconnects. Use distinct names. See [build and test instructions](tests/VideoSharing.md#macos-build-and-test).

**Spout for Windows** · Use Video Send to publish a video output over Spout. Select a sender in Video Receive and patch OUT to Monitor. Spout is compiled into the plugin. No separate Spout DLL is required. To [send Theia Output over Spout](https://rewired.github.io/signal-cult-video-vcv/#theia), patch the bridge’s VIDEO OUT to Video Send.

## Rendering performance

Right-click [Format Master](https://rewired.github.io/signal-cult-video-vcv/#FormatMaster) and enable **GPU profiling**. Reopen the menu during playback to compare each module’s own GPU time with the time including its inputs. **Half-size live canvas** reduces both dimensions during playback and leaves offline output resolution unchanged. Pattern then labels its preview size **Live 1/2**. The **Decode** counters show direct uploads, pool use and extra allocations. Each Media row reports decoded and uploaded fps, skipped pictures and average pipe read time.

Media automatically converts eligible limited-range BT.709 4:2:0 clips on the GPU, including ping-pong previews. Disable **Native BT.709 4:2:0** for RGB interpolation. Existing takes keep their recorded path. Software decoding defaults to Auto, with 4 or 6 threads available. Experimental **D3D11VA** uses P010 for compatible 10-bit HEVC clips outside ping-pong on Windows. Set these options before recording. See [performance checks](tests/Performance.md) for controlled comparisons.

## Recording and video clips on Windows

Recorder uses `ffmpeg.exe` to export video with Rack audio. For video clips and animated GIFs in Media, install both `ffmpeg.exe` and `ffprobe.exe`. Media uses ffprobe to read clip metadata. Without the pair, Windows can still decode some clips at 8 bits.

1. Open the [official FFmpeg download page](https://ffmpeg.org/download.html) and choose a [Windows build from Gyan](https://www.gyan.dev/ffmpeg/builds/). The release essentials ZIP contains both tools.
2. Extract the ZIP and add the absolute path of its `bin` folder to your Windows user `Path`.
3. Open a new terminal, run `ffmpeg -version` and `ffprobe -version`, then restart Rack.

Wait for Media to show the source before recording. Keep each original file unchanged at its recorded path. A take stores frame selections and blend amounts. It references the original files for every render. Patch Media OUT to Recorder VIDEO and Media L/R to Recorder L/MONO and R. Recorder captures stereo.

**Ping-pong playback** · Turn on LOOP, then right-click Media and select **Ping-pong loop**. The picture and clip audio travel from IN to OUT and back. Pulses per clip sets the length of one direction. PLAYHEAD CV still maps 0–10 V directly to IN–OUT. FFmpeg reads earlier frames in the background. Above 2,073,600 pixels, ping-pong playback uses a smaller live preview (1280 × 720 for UHD). Offline renders use the original resolution.

**Clip audio** starts decoding when you patch an audio output. Wait for the channel count. Media uses the first audio track in a clip of known duration. L/R duplicate mono or mix surround down to stereo. POLY carries 1–8 channels in decoder order, up to 7.1. Use [VCV Split](https://library.vcvrack.com/Fundamental/Split) to process them separately. Audio outputs use ±5 V. Speed changes affect pitch. Large seeks can briefly mute the output while data loads.

## Three music videos made in VCV Rack

**Flashing images.** Select a still to watch the track on YouTube. Each tutorial pairs a short stereo excerpt with a scene-by-scene walkthrough.

| [Blacker Vespers](https://youtu.be/p4tpD6cu3o8) | [Druckkammer](https://youtu.be/Yor1v_KSNAs) | [The Architecture of Silence](https://youtu.be/JnArLdIyt3c) |
| --- | --- | --- |
| [![Blacker Vespers](docs/vespers/part4.jpg)](https://youtu.be/p4tpD6cu3o8) | [![Druckkammer](docs/druckkammer/part6.jpg)](https://youtu.be/Yor1v_KSNAs) | [![The Architecture of Silence](docs/labyrinth/part4.jpg)](https://youtu.be/JnArLdIyt3c) |
| Follow the trails left by the feedback loop as the waves fold over each other. | See how simple shapes form a mushroom in front of the Brandenburg Gate. | Fly through a fractal corridor and watch the cube twist with each snare hit. |
| [Tutorial](https://rewired.github.io/signal-cult-video-vcv/#blacker) · [Patch](docs/vespers/Blacker%20Vespers.vcv) | [Tutorial](https://rewired.github.io/signal-cult-video-vcv/#druckkammer) · [Patch](docs/druckkammer/Druckkammer.vcv) | [Tutorial](https://rewired.github.io/signal-cult-video-vcv/#labyrinth) · [Patch](docs/labyrinth/The%20Architecture%20of%20Silence.vcv) |

## Make your first image

1. Download the Windows plugin from the [latest release](https://github.com/rewired/signal-cult-video-vcv/releases/latest). You’ll also find the offline HTML manual and a ZIP of example patches there.
2. In Rack, choose **Help → Open user folder** and quit Rack. Copy the `.vcvplugin` file into `plugins-win-x64`, then restart Rack.
3. Add **Pattern** and **Monitor**. Select **Rings** in Pattern and connect **OUT** to Monitor **IN**. Red rings mark video ports. Turn **Speed** through zero to reverse the motion.

Install [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey) for the examples. Open [Rings.vcv](Rings.vcv) to see how a second Pattern bends the rings through **Warp**. Turn down **Feedback** to see how much of the image comes from previous frames.

## Cable colors

[Download the **signal cult** preset](https://raw.githubusercontent.com/rewired/signal-cult-video-vcv/main/docs/signal%20cult.vcvm) for [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey). Enable loading and saving colors and key mappings in Inklen, then load `signal cult.vcvm` from the module’s preset menu. This replaces Rack’s global cable palette.

The first four colors follow **Omri Cohen’s cable color convention**. Signal Cult adds four colors for video. Press a number while dragging a cable.

| Key | Color | Signal | Key | Color | Signal |
| --- | --- | --- | --- | --- | --- |
| 1 | Red | Audio | 5 | Purple | Video |
| 2 | Yellow | Pitch (V/oct) | 6 | Charcoal | Masks and key |
| 3 | Green | Modulation and other CV | 7 | Burnt orange | Distance fields |
| 4 | Blue | Clock, gates and triggers | 8 | Light gray | Color channels and alpha |

## Explore the visual manual

- [Drum visuals](https://rewired.github.io/signal-cult-video-vcv/#drum-visuals) · Use the kick, snare and hi-hat to animate a picture.
- [SDF workshop](https://rewired.github.io/signal-cult-video-vcv/#sdf) · Combine shapes, cut holes and turn outlines into masks.
- [Fractal](https://rewired.github.io/signal-cult-video-vcv/#Fractal) · Pick a fractal family and move the camera through it.
- [Recorder](https://rewired.github.io/signal-cult-video-vcv/#Recorder) · Capture a performance with stereo audio and render it offline. In Format Master, set the project folder and output, then choose **Save and render**. Use **REC / STOP** twice on Recorder. Install FFmpeg on PATH for video export.

Right-click any Signal Cult module and choose **Manual** to open its chapter.

## Play a music patch

The three music patches use **Drift** from [Signal Cult Audio](https://github.com/rewired/signal-cult-audio-vcv). Follow the module links in the track’s tutorial before opening the patch. Select your audio interface, press **Shift+1** to jump to the monitor and press **RUN**. To start over, stop playback and tap **RST**.

## Build from source

Install Git LFS and run `git lfs pull` after cloning to retrieve the Rack captures and three tutorial videos for manual builds. A plugin-only build does not need those media. See [Renderer tests](tools/Renderers.md) for the isolated graph host and Take Lab. These developer programs are built separately.

Use MSYS2 MinGW64 with Rack SDK 2.6.6 on Windows. Set `RACK_DIR` to the SDK directory.

```sh
make -j2 RACK_DIR="$RACK_DIR" dist
```

The plugin package appears in `dist/`. To rebuild the offline manual and the example archive, run `python -X utf8 docs/build.py` with Python 3.10 or later. The offline build requires Pillow with WebP support (`python -m pip install Pillow`) and FFmpeg on PATH with libvpx-vp9 and libopus. It caches transcoded previews in `build/manual-cache/`. The standalone HTML includes the module loops and three 12-second stereo excerpts. The chapter links open the full tracks on YouTube. The original MP4 files are optional.

The offline build writes the patches ZIP with the visual manual and `signal cult.vcvm` to `release/v<version>/`. It also writes the standalone HTML downloads and `SHA256SUMS.txt` there. Place the built plugin in that folder first to include its checksum. `--site` builds only the web edition.

The [shared manual engine](shared/kit/guidelines/DOCS-TEMPLATE-GUIDE.md) reads `docs/manual.json`. Edit `docs/prepare.py` for Rack captures and media, and `docs/hooks.js` for tutorials. Run `node shared/kit/docs/check_manual.cjs --site _site --offline "Signal Cult - Visual Manual.html" --extra docs/check-extra.cjs` with Playwright installed to test the panels, image comparisons, lessons and downloads.

For the web version, run `python -X utf8 docs/build.py --site _site` with a fresh output directory. GitHub Actions publishes the manual to GitHub Pages when its sources change on `main`.

## License

Signal Cult Video is licensed under the GNU General Public License, version 3 or any later version ([GPL-3.0-or-later](LICENSE)). See [credits and exclusions](NOTICES.md) for the scope of the license and third-party terms. Signal Cult Video is independent of VCV.

The test hosts and renderers are source-only developer tools and are outside the plugin package.

**Music and sound recordings © 2026 Signal Cult.** The software license excludes all compositions, musical sequences in the patches and sound recordings, including tutorial soundtracks. You may play, study and experiment with the examples. Anyone, including the VCV Library, may distribute complete, unmodified official example packages free of charge with all notices intact. Separate publication, sampling and commercial use of the supplied music and recordings require permission. See [music permissions](NOTICES.md#music).

[Changelog](CHANGELOG.md) · [Signal Cult Audio](https://github.com/rewired/signal-cult-audio-vcv)
