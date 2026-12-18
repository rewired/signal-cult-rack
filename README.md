# Signal Cult Video for VCV Rack

> **Open beta · Windows x64 only for now** · **Transparency** — This plugin was coded with AI assistance.

**[Open the visual manual](https://rewired.github.io/signal-cult-video-vcv/)** · [Blacker Vespers tutorial](https://rewired.github.io/signal-cult-video-vcv/#blacker) · [Druckkammer tutorial](https://rewired.github.io/signal-cult-video-vcv/#druckkammer) · [The Architecture of Silence](https://rewired.github.io/signal-cult-video-vcv/#labyrinth) (flashing images)

Patch a video synthesizer in the same rack as your instruments. Use a drum envelope to open a mask, let chords change a gradient, or send an image through a feedback loop and process each echo.

<a href="https://youtu.be/p4tpD6cu3o8"><img src="docs/vespers/part4.jpg" alt="Blacker Vespers — blue and green interference waves" width="49%"></a> <a href="https://youtu.be/Yor1v_KSNAs"><img src="docs/druckkammer/part6.jpg" alt="Druckkammer — a geometric mushroom under the Brandenburg Gate" width="49%"></a>

[Watch Blacker Vespers](https://youtu.be/p4tpD6cu3o8) · [Watch Druckkammer](https://youtu.be/Yor1v_KSNAs) (contains flashing images) · [Deutsche Anleitung](README.de.md)

## Download v0.7.1

**Windows x64 only.** Tested with VCV Rack 2.6.6. Rack displays the plugin version as **2.0.7.1**. There are no macOS or Linux builds in this release.

- [Windows plugin](https://github.com/rewired/signal-cult-video-vcv/releases/download/v0.7.1/SignalCult-2.0.7.1-win-x64.vcvplugin)
- [Offline visual manual](https://github.com/rewired/signal-cult-video-vcv/releases/download/v0.7.1/SignalCult-0.7.1-Manual.html)
- [50 example patches](https://github.com/rewired/signal-cult-video-vcv/releases/download/v0.7.1/SignalCult-0.7.1-Patches.zip)
- [SHA-256 checksums](https://github.com/rewired/signal-cult-video-vcv/releases/download/v0.7.1/SHA256SUMS.txt) · [Release notes](https://github.com/rewired/signal-cult-video-vcv/releases/tag/v0.7.1)

In Rack, choose **Help → Open user folder**. Close Rack, copy the downloaded `.vcvplugin` file into `plugins-win-x64` in that folder, then restart Rack. Open the downloaded HTML manual in a browser. For video recording, install FFmpeg separately and make sure Windows can find `ffmpeg.exe` on your PATH.

Right-click any Signal Cult module and choose **Manual** or press **Ctrl+F1** while hovering over it to open the corresponding chapter.

## Make your first image

1. Add **Format Master**, **Pattern** and **Monitor**. Set Format Master to 480 × 270 at 24 fps. Leave it unpatched.
2. Select **Rings** in Pattern and connect **OUT** to Monitor **IN**. Red rings identify video ports. Turn **Speed** through zero to reverse the motion.
3. Patch a bipolar LFO to a parameter's CV input. Ctrl + right-click its knob and select **±5 V** to use the full range.

Open [Rings.vcv](Rings.vcv) to see a second Pattern drive Warp while Feedback rotates and scales the previous frame.

## Explore the 42 modules

Connect **Fractal OUT** to Monitor and try the ten families. For a solid model, choose two of the fifteen shapes in **Distance Field 3D** and subtract B from A. Both modules render the lit image, depth, normals, mask, orbit, iteration count and ambient occlusion together. Start with Live for a half-resolution render on each axis. Send MASK to **Fast Blur** to soften the silhouette or use it to limit the blur on a second image.

| Task | Modules |
| --- | --- |
| Set up, preview and capture | Format Master, Media, Monitor, Recorder |
| Generate images and fields | Pattern, Noise, Field Oscillator, Interference Field, Color Synth, Color Source, Coordinates |
| Build shapes and masks | Distance Field, Distance Field 3D, Fractal, SDF Boolean, Distance Transform, Key |
| Mix, move and repeat | Blend, Blend+, Transform, Warp, Scatter, Feedback, Time Field |
| Work with color and channels | Split, Join, Grade, Curves, Color Ramp, Transfer Function |
| Connect audio and video | Vector Scope, Video to Signal, Signal to Video |
| Process the image | Filter, Fast Blur, Pixelate, Composite, CRT SIM, Broken FM, Raster Rupture, Grid Rot, Bucket Rot |

## Play the music patches

[Blacker Vespers](docs/vespers/Blacker%20Vespers.vcv) and [Druckkammer](docs/druckkammer/Druckkammer.vcv) include a wired Recorder with stereo audio. Both tracks use three instances of **Drift** from [Signal Cult Audio](https://github.com/rewired/signal-cult-audio-vcv) to sequence the music and visuals. Install [Drift v0.0.8](https://github.com/rewired/signal-cult-audio-vcv/releases/tag/v0.0.8), VCV Fundamental, Valley and Vult Modules Free before opening either patch. Select your audio interface in Rack before playback. The manual includes links to the required modules and scene-by-scene instructions.

**Music and sound recordings © 2026 Signal Cult. All rights reserved.** The software license excludes all three compositions, the musical sequences in the patches and the recorded soundtracks. You may play the tutorials and run the example patches.

## Build from source

Use MSYS2 MinGW64 with Rack SDK 2.6.6 on Windows. Set `RACK_DIR` to the SDK directory.

```sh
make -j2 RACK_DIR="$RACK_DIR" dist
```

The plugin package appears in `dist/`. To rebuild the offline manual and the example archive, run `python -X utf8 docs/build.py` with Python 3.10 or later. The offline build requires Pillow with WebP support (`python -m pip install Pillow`) and FFmpeg on PATH with libvpx-vp9 and libopus. It caches transcoded previews in `build/manual-cache/`. The standalone HTML includes the module loops and three 12-second stereo excerpts. The chapter links open the full tracks on YouTube. The original MP4 files are optional.

For the web version, run `python -X utf8 docs/build.py --site _site` with a fresh output directory. GitHub Actions publishes the manual to GitHub Pages when its sources change on `main`.

## License

The original software uses [BSD 3-Clause with Commons Clause 1.0](LICENSE). The Commons Clause restricts selling the software. See [credits and exclusions](NOTICES.md) for music, artwork, fonts and other third-party material. Signal Cult Video is independent of VCV.
