# Signal Cult Video · 45 modules for video synthesis inside VCV Rack

[← Signal Cult · All manuals and downloads](https://rewired.github.io/signal-cult-vcv/)

**Upgrading older patches?** Audio 0.0.9 and Video 0.9.1 change the plugin IDs. Back up your files, install both new plugins for mixed patches and use [the offline migration tool](docs/Signal%20Cult%20Migration.html) from the extracted Patches ZIP. [Migration steps](CHANGELOG.md).

**Generate music and visuals in real time in the same VCV Rack patch.** Use a kick drum to open a mask, send a waveform to a vector scope or feed the last frame back into the next one.

**[Download](https://github.com/rewired/signal-cult-video-vcv/releases/latest)** · [Visual manual](https://rewired.github.io/signal-cult-video-vcv/) · [Deutsch](README.de.md)

> **Open beta · Windows x64 only for now** · **Transparency** — This plugin was coded with AI assistance.

**[Theia Bridge](https://rewired.github.io/signal-cult-video-vcv/#Splice) is experimental.** It depends on Theia 2.0.0 display internals and may stop working after updates. Save a copy before trying [Tape Loop](docs/Tape%20Loop.vcv). Live preview only.

**Spout for Windows** · Use Video Send to publish a video output over Spout. Select a sender in Video Receive and patch OUT to Monitor. The plugin includes the Spout runtime.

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

For the web version, run `python -X utf8 docs/build.py --site _site` with a fresh output directory. GitHub Actions publishes the manual to GitHub Pages when its sources change on `main`.

## License

This Windows plugin is distributed free of charge under the [VCV Rack Non-Commercial Plugin License Exception](https://vcvrack.com/manual/PluginLicensing). The manifest uses `proprietary` because the additional Commons Clause restricts sale. The exact license is in LICENSE. Reassess the Rack license before any paid distribution or port outside Rack. The test hosts and renderers are source-only developer tools and are outside the plugin package.

The original software uses [BSD 3-Clause with Commons Clause 1.0](LICENSE). The Commons Clause restricts selling the software. See [credits and exclusions](NOTICES.md) for music, artwork, fonts and other third-party material. Signal Cult Video is independent of VCV.

**Music and sound recordings © 2026 Signal Cult. All rights reserved.** The software license excludes all three compositions, the musical sequences in the patches and the recorded soundtracks. You may play the tutorials and run the example patches.

[Changelog](CHANGELOG.md) · [Signal Cult Audio](https://github.com/rewired/signal-cult-audio-vcv)
