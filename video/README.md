# Signal Cult Video · 72 modules for video synthesis inside VCV Rack

[Signal Cult manuals and downloads](https://docs.signal-cult.works/) · VCV Rack 2 on Windows x64, Linux x64 or **macOS 11.0 Big Sur or later** (Intel or Apple Silicon).

**Video clips and export require separate tools.** Install both `ffmpeg` and `ffprobe` for full video support. Media uses `ffprobe` to read metadata and `ffmpeg` to decode video clips, clip audio and animated GIFs. Recorder uses `ffmpeg` for video export. You can generate visuals in Rack without either tool.

Signal Cult does not bundle these programs. Choose an FFmpeg build for your platform and the codecs you need. Available codecs and license terms vary by build. [Installation instructions](#installing-ffmpeg-and-ffprobe)

**Shader Rite Audio** feeds live levels, spectrum and history to Shader Rite. Try the Telemetry preset to see the response. [Imprint](../particles/) scans an image for pitch, triggers and dynamics. Its chapter is in the Particles manual.

**Pitch Halo** · Patch up to 16 pitch and gate pairs into a moving piano roll. Choose one of eight styles and use Trace to draw changes in colour, width or motion along each note. Send IMAGE to Monitor or process the notes through VEC and Vector Render.

**Scenes in 2.2.0** · Try [three guided patches](../docs/scenes/TUTORIAL.md) to switch pictures from Drift, select a Drift bank from Scenes or crossfade layers with Blend+. Use [Signal Cult 2.2.0](../docs/2.2.0.md).

**[Tidal Memory](docs/Tidal%20Memory.md) · 0.9.13** · Islands tracks connected regions in a growing Reaction Diffusion mask. Time Field delays each island’s color while Relief lifts the surface on every kick. Download the patch in all four chapters.

**[Molten Tide](docs/Molten%20Tide.md) · 0.9.12** · Relief lights video height maps and RGB normals. Send Reaction Diffusion OUT to HGT, then sweep AZIMUTH. OUT, NORM, DIFF, SPEC and SHADE are separate video outputs. Download the demo in the Relief and Reaction Diffusion chapters.

**[Cellular Current](docs/Cellular%20Current.md) · 0.9.11** · Reaction Diffusion grows seven starting patterns from procedural or external seeds. Flow Field generates vectors and reads gradients, contours and angle maps. Patch FLOW to Reaction Diffusion for advection or to Tile Sampler for orientation. Download the patch from either chapter in the visual manual.

**[Quarter Turn](docs/Quarter%20Turn.md) · 0.9.10** · [Video Quantizer](https://docs.signal-cult.works/video/#VideoQuantizer) reduces RGB, luminance or a single channel to 2–64 levels. [Tile Sampler](https://docs.signal-cult.works/video/#TileSampler) reads six maps per cell. For quarter turns, patch grayscale Noise through a four-step quantizer and connect LOW to ROT. Connect HIGH to SCL for four nonzero sizes.

[Plate](https://docs.signal-cult.works/video/#Plate) · The new 8 HP Plate labels a row and previews a video signal. Connect IN at the bottom. Portrait and landscape frames share a fixed jack position. Double-click the picture for fullscreen.

[← Signal Cult · All manuals and downloads](https://docs.signal-cult.works/)

**Combined beta** · Audio, Video and Link now ship together as **Signal Cult** (`SignalCult`). Install the combined package once. This directory contains the Video source and manual. Standalone builds are for development only.

Use the example patches from this revision. Earlier personal patches, presets and takes may need to be recreated. Keep a backup of your original files and the matching old builds.

**Generate music and visuals in real time in the same VCV Rack patch.** Use a kick drum to open a mask, send a waveform to a vector scope or feed the last frame back into the next one.

**[Signal Cult](https://docs.signal-cult.works/)** · [Visual manual](https://docs.signal-cult.works/video/) · [Deutsch](README.de.md)

> **Open beta** · **Transparency** — This plugin was coded with AI assistance.

**[Theia Bridge](https://docs.signal-cult.works/video/#Splice) is experimental.** Tested with Theia 2.0.0 and 2.1.0. The bridge checks each direction separately. Other versions are untested and changes to display internals can crash Rack. Save a copy before trying [Tape Loop](docs/Tape%20Loop.vcv). Live preview only.

**PipeWire for Linux** · Connect a video output to Video Send and give the source a unique name. In Video Receive, select that source and patch OUT to Monitor. Use a running PipeWire session with a session manager such as WirePlumber. The status shows DMA-BUF on compatible EGL contexts and SHM for the shared-memory fallback, including GLX. Both modes use packed BGRA with alpha. See [Linux setup and tests](tests/VideoSharing.md#linux-pipewire).

**Syphon for macOS** · In native Intel and Apple Silicon packages, connect a video output to Video Send and select its name in a Syphon client. In Video Receive, select a running Syphon server and patch OUT to Monitor. Active sender picks the first available server and stays with it until it disconnects. Use distinct names. See [build and test instructions](tests/VideoSharing.md#macos-build-and-test).

**Spout for Windows** · Use Video Send to publish a video output over Spout. Select a sender in Video Receive and patch OUT to Monitor. Spout is compiled into the plugin. No separate Spout DLL is required. To [send Theia Output over Spout](https://docs.signal-cult.works/video/#theia), patch the bridge’s VIDEO OUT to Video Send.

## Rendering performance

Right-click [Format Master](https://docs.signal-cult.works/video/#FormatMaster) and enable **GPU profiling**. Reopen the menu during playback to compare each module’s own GPU time with the time including its inputs. **Half-size live canvas** reduces both dimensions during playback and leaves offline output resolution unchanged. Pattern then labels its preview size **Live 1/2**. The **Decode** counters show direct uploads, pool use and extra allocations. Each Media row reports decoded and uploaded fps, skipped pictures and average pipe read time.

Media automatically converts eligible limited-range BT.709 4:2:0 clips on the GPU, including ping-pong previews. Disable **Native BT.709 4:2:0** for RGB interpolation. Existing takes keep their recorded path. Software decoding defaults to Auto, with 4 or 6 threads available. Experimental **D3D11VA** uses P010 for compatible 10-bit HEVC clips outside ping-pong on Windows. Set these options before recording. See [performance checks](tests/Performance.md) for controlled comparisons.

## Installing FFmpeg and ffprobe

### Recording and video clips on Windows

1. Open the [official FFmpeg download page](https://ffmpeg.org/download.html) and choose a [Windows build from Gyan](https://www.gyan.dev/ffmpeg/builds/). The release essentials ZIP contains both tools.
2. Extract the ZIP and add the absolute path of its `bin` folder to your Windows user `Path`.

### macOS and Linux

Install a package that includes both tools with your package manager or visit the [FFmpeg download page](https://ffmpeg.org/download.html). Make sure both programs are on your PATH.

### Check the installation

Open a new terminal, run `ffmpeg -version` and `ffprobe -version`, then restart Rack once both commands print a version. Without the pair, Windows can still decode some clips at 8 bits.

Wait for Media to show the source before recording. Keep each original file unchanged at its recorded path. A take stores frame selections and blend amounts. It references the original files for every render. Patch Media OUT to Recorder VIDEO and Media L/R to Recorder L/MONO and R. Recorder captures stereo.

**Ping-pong playback** · Turn on LOOP, then right-click Media and select **Ping-pong loop**. The picture and clip audio travel from IN to OUT and back. Pulses per clip sets the length of one direction. PLAYHEAD CV still maps 0–10 V directly to IN–OUT. FFmpeg reads earlier frames in the background. Above 2,073,600 pixels, ping-pong playback uses a smaller live preview (1280 × 720 for UHD). Offline renders use the original resolution.

**Clip audio** starts decoding when you patch an audio output. Wait for the channel count. Media uses the first audio track in a clip of known duration. L/R duplicate mono or mix surround down to stereo. POLY carries 1–8 channels in decoder order, up to 7.1. Use [VCV Split](https://library.vcvrack.com/Fundamental/Split) to process them separately. Audio outputs use ±5 V. Speed changes affect pitch. Large seeks can briefly mute the output while data loads.

## Three music videos made in VCV Rack

**Flashing images.** Select a still to watch the track on YouTube. Each tutorial pairs a short stereo excerpt with a scene-by-scene walkthrough.

| [Blacker Vespers](https://youtu.be/p4tpD6cu3o8) | [Druckkammer](https://youtu.be/Yor1v_KSNAs) | [The Architecture of Silence](https://youtu.be/JnArLdIyt3c) |
| --- | --- | --- |
| [![Blacker Vespers](docs/vespers/part4.jpg)](https://youtu.be/p4tpD6cu3o8) | [![Druckkammer](docs/druckkammer/part6.jpg)](https://youtu.be/Yor1v_KSNAs) | [![The Architecture of Silence](docs/labyrinth/part4.jpg)](https://youtu.be/JnArLdIyt3c) |
| Follow the trails left by the feedback loop as the waves fold over each other. | See how simple shapes form a mushroom in front of the Brandenburg Gate. | Fly through a fractal corridor and watch the cube twist with each snare hit. |
| [Tutorial](https://docs.signal-cult.works/video/#blacker) · [Patch](docs/vespers/Blacker%20Vespers.vcv) | [Tutorial](https://docs.signal-cult.works/video/#druckkammer) · [Patch](docs/druckkammer/Druckkammer.vcv) | [Tutorial](https://docs.signal-cult.works/video/#labyrinth) · [Patch](docs/labyrinth/The%20Architecture%20of%20Silence.vcv) |

## Make your first image

1. Choose the combined `SignalCult` build matching your Rack platform and architecture.
2. In Rack, choose **Help → Open user folder** and quit Rack. Copy the packed `.vcvplugin` to the matching `plugins-<platform>-<architecture>` folder, restart Rack and search for **Signal Cult**.
3. Add **Pattern** and **Monitor**. Select **Rings** in Pattern and connect **OUT** to Monitor **IN**. Magenta rings mark image ports. Turn **Speed** through zero to reverse the motion.

Install [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey) for the examples. Open [Rings.vcv](Rings.vcv) to see how a second Pattern bends the rings through **Warp**. Turn down **Feedback** to see how much of the image comes from previous frames.

## Cable colors

[Download the **signal cult** preset](https://raw.githubusercontent.com/rewired/signal-cult-rack/main/video/docs/signal%20cult.vcvm) for [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey). Enable loading and saving colors and key mappings in Inklen, then load `signal cult.vcvm` from the module’s preset menu. This replaces Rack’s global cable palette.

The first four colors follow **Omri Cohen’s cable color convention**. Signal Cult adds five colors for video. Press a number while dragging a cable.

Video sockets use the corresponding primary cable color as a ring, with a wider ring on outputs. The ring identifies the socket's signal type even when no cable is connected. On Signal Cult sockets, the plug LED lights steadily in the cable's primary color once both ends are connected.

| Key | Color | Signal | Key | Color | Signal |
| --- | --- | --- | --- | --- | --- |
| 1 | Red | Audio | 5 | Magenta | Video |
| 2 | Yellow | Pitch (V/oct) | 6 | Charcoal | Masks and key |
| 3 | Green | Modulation and other CV | 7 | Orange | Distance fields |
| 4 | Blue | Clock, gates and triggers | 8 | Light gray | Color channels and alpha |
| | | | 9 | Turquoise | Vector scenes and attributes |

## Explore the visual manual

- [Drum visuals](https://docs.signal-cult.works/video/#drum-visuals) · Use the kick, snare and hi-hat to animate a picture.
- [SDF workshop](https://docs.signal-cult.works/video/#sdf) · Combine shapes, cut holes and turn outlines into masks.
- [Fractal](https://docs.signal-cult.works/video/#Fractal) · Pick a fractal family and move the camera through it.
- [Recorder](https://docs.signal-cult.works/video/#Recorder) · Capture a performance with stereo audio and render it offline. In Format Master, set the project folder and output, then choose **Save and render**. Use **REC / STOP** twice on Recorder. Install FFmpeg on PATH for video export.

Right-click any Signal Cult module and choose **Manual** to open its chapter.

## Play a music patch

The three music patches use **Drift** from [Signal Cult Audio](https://github.com/rewired/signal-cult-rack/tree/main/audio). Follow the module links in the track’s tutorial before opening the patch. Select your audio interface, press **Shift+1** to jump to the monitor and press **RUN**. To start over, stop playback and tap **RST**.

## Component development build

Install Git LFS and run `git lfs pull` after cloning to retrieve the Rack captures and three tutorial videos for manual builds. A plugin-only build does not need those media. See [Renderer tests](tools/Renderers.md) for the isolated graph host and Take Lab. These developer programs are built separately.

Use MSYS2 MinGW64 with Rack SDK 2.6.6 on Windows. Set `RACK_DIR` to the SDK directory.

```sh
make -j2 RACK_DIR="$RACK_DIR" dist
```

The plugin package appears in `dist/`. To rebuild the offline manual and the example archive, run `python -X utf8 docs/build.py` with Python 3.10 or later. The offline build requires Pillow with WebP support (`python -m pip install Pillow`) and FFmpeg on PATH with libvpx-vp9 and libopus. It caches transcoded previews in `build/manual-cache/`. The standalone HTML includes the module loops and three 12-second stereo excerpts. The chapter links open the full tracks on YouTube. The original MP4 files are optional.

The offline build writes the patches ZIP with the visual manual and `signal cult.vcvm` to `release/v<version>/`. It also writes the standalone HTML downloads and `SHA256SUMS.txt` there. Place the built plugin in that folder first to include its checksum. `--site` builds only the web edition.

The manual reads [individual Rack captures](docs/captures/) directly. Git LFS stores PNG, WebP and WebM files. Git stores the text, TSV and JSON metadata with their original line endings. Replace individual files in place and review the diff before committing. For a full Rack session, pass the capture directory as the positional argument to `docs/build.py`. This imports selected files into `docs/captures/` and leaves unrelated files alone. Omit the argument for a read-only build of the capture sources.

The [shared manual engine](../shared/kit/guidelines/DOCS-TEMPLATE-GUIDE.md) reads `docs/manual.json`. Edit `docs/prepare.py` for Rack captures and media, and `docs/hooks.js` for tutorials. Run `node ../shared/kit/docs/check_manual.cjs --site _site --offline "Signal Cult - Visual Manual.html" --extra docs/check-extra.cjs` with Playwright installed to test the panels, image comparisons, lessons and downloads.

For the web version, run `python -X utf8 docs/build.py --site _site` with a fresh output directory. Build manuals locally. Publishing is a separate step.

## License

Signal Cult Video is licensed under the GNU General Public License, version 3 or any later version ([GPL-3.0-or-later](LICENSE)). See [credits and exclusions](NOTICES.md) for the scope of the license and third-party terms. Signal Cult Video is independent of VCV.

The test hosts and renderers are source-only developer tools and are outside the plugin package.

**Music and sound recordings © 2026 Signal Cult.** The software license excludes all compositions, musical sequences in the patches and sound recordings, including tutorial soundtracks. You may play, study and experiment with the examples. Anyone, including the VCV Library, may distribute complete, unmodified official example packages free of charge with all notices intact. Separate publication, sampling and commercial use of the supplied music and recordings require permission. See [music permissions](NOTICES.md#music).

[Changelog](CHANGELOG.md) · [Signal Cult Audio](https://github.com/rewired/signal-cult-rack/tree/main/audio)
