# Changelog

## 2.3.2

- **Blend+** now records blend mode changes in Rack's undo history. Use Ctrl+Z (Cmd+Z on macOS) to restore the previous mode. Selecting the current mode again preserves the redo history. This also applies to other Video menus that use the same control. [Issue #3](https://github.com/rewired/signal-cult-rack/issues/3)

## 2.3.0

IMAGE, MASK and CHANNEL jacks support analog video. Auto keeps native video on direct connections. Right-click a jack to choose the voltage encoding or decoder. The Video manual includes scope comparisons and timing examples in **Analog video over Rack cables**.

**Breaking change during beta** — The new Analog Input parameter on Luma Drive can shift automation indices in older take files. Use the original build to render those takes or record them again. There is no automatic conversion.

## 2.2.2

Right-click a direct CV control and open **Signal Cult Video default range** to choose 0–10 V or ±5 V for new modules. Existing modules keep their settings. Older patches without saved ranges still open at 0–10 V.

## 2.2.0

[Combined changelog](../CHANGELOG.md) · [Scenes examples](../docs/scenes/TUTORIAL.md)

Scenes stores knobs, faders, buttons and menu choices across a video patch on eight pads and recalls them as cuts or fades. Pads change at once, on the beat or on the bar and can lead or follow Drift through one CV cable. Each pad has its own name and color and stays lit in a dark room. The palette starts with the cable colors and accepts changes and own colors. PADS takes one gate per pad through a polyphonic cable and sends a gate for the active pad. Rest the mouse on a pad to see where it moves each knob, marked in the color of the pad across the rack, along with its name and an optional note. Dock Scenes + 8 and Scenes + 16 on the right, alone or in a row, for up to 40 pads.

Video knobs and faders now show a dot when MIDI-Map or Scenes controls them.

- **Scenes** expands the polyphonic gate output only as needed. The examples cover Drift control in both directions and Blend+ fades.
- **SVG** supports CV-controlled keyframe morphing and embedded frames. Fixed rendering, reload and point-limit handling.
- **Mesh and Mesh CV** handle GLB morph targets, materials, playback sync and expander bypass more consistently.
- **Shader Cult** tracks the applied shader file when watching for changes. Fixed GLSL reload, offscreen rendering and GPU audio processing.
- **Text Cue** preserves untimed cues. **Recorder** and take replay handle automation and transport changes more reliably.
- Raster processing exchanges complete frames without blocking audio processing. Rendering clears stale feedback after discontinuities. Removing a stacked cable switches to the remaining source.
- Video ports use signal colors. Plug LEDs stay steady.

## 2.1.4

The manual uses zoomable SVG panels in both themes. Panel lettering uses embedded Rack and Signal Cult fonts.

Digital video cables now use a broad signal-color spiral with a narrower contrast stripe for all five signal types. The white sleeve markings use narrow and wide rings to identify Channel, Mask, Distance, Image and Vector connections independently of color. The nine-color Inklen preset introduces magenta for images, bright orange for signed distance, and turquoise for VEC on key 9.

Shape and Vector Render retain their parameter assignments and VEC routing when opening 2.1.3 patches. Existing Vector Render instances stay at 12 HP so adjacent modules keep their positions. Newly added instances use the expanded 2.1.4 layout.

## 2.1.3

The preview window supports aspect-preserving resizing and double-click fullscreen. Escape returns to windowed mode or closes a windowed preview. Video controls use the shared CV and preset lock widgets.

## 2.1.2

On macOS builds without Syphon, Video Send and Video Receive show a stop sign and a direct link to the relevant manual chapter. GitHub macOS packages continue to include Syphon.

## 2.1.1 · Video sharing

Video Send and Video Receive now support PipeWire on Linux and Syphon in native macOS builds for Intel and Apple Silicon. Linux uses linear DMA-BUF on compatible EGL systems and shared memory on GLX or when a peer requires it. Windows continues to use Spout. Builds without a sharing backend preserve the sender name and flip setting. All 52 module IDs are unchanged. Existing patches need no migration.

## 2.1.0 · VCV Library candidate

The Rack manifest, package and manual now share one version. Routine updates increment the final number, starting with 2.1.1 and 2.1.2. A larger version change requires an explicit milestone. Existing module IDs and patch connections stay unchanged.

The five intense Grid Rot presets retain their values and order with shorter names. The heart field uses a square and circular caps. Updated third-party notices and official example sharing terms accompany the package.

## v0.9.14

The visual manual keeps the selected port or parameter description directly below the control list on desktop and below the panel on phones. Plate includes live preview examples. FFmpeg setup and MP4 export each have a separate chapter. Existing patches need no migration.

## v0.9.13

Track connected regions with Islands and try Tidal Memory in Islands, Reaction Diffusion, Time Field and Relief. Video Send and Receive now use SpoutGL built into the Windows plugin. All 52 panels have new light and dark Rack captures. Existing patches need no migration.

## v0.9.10 · Tile Sampler and Video Quantizer

- Tile Sampler repeats an RGBA source or a built-in wedge on a grid of up to 96 × 96 cells. Control scale, rotation, density, color, opacity and vector orientation with separate maps.
- Video Quantizer turns RGB, brightness or one channel into 2–64 levels. LOW, HIGH and FULL give different output ranges. Modulate STEPS with CV.
- Download Quarter Turn from either new manual chapter or open it in the Patches ZIP. Change STEPS from 4 to 8 to get diagonal wedges, eight sizes and eight shades in time with a kick.

No patch migration is required from 0.9.9. Quarter Turn also requires Signal Cult Audio for Drift.

## v0.9.9 · Media playback and loop preparation

- Media automatically uses GPU conversion for explicitly tagged, limited-range BT.709 4:2:0 video with left-sited chroma, even dimensions and 8 or 10 bits. This includes ping-pong previews. Unsupported clips keep RGB decoding. Chroma interpolation can look different. Turn off **Native BT.709 4:2:0** in Media before recording to force RGB. Existing takes keep their recorded path.
- Opaque high-depth clips use RGB48 and four scale threads. The software decoder defaults to Auto. Choose four or six decoder threads per Media module to test CPU headroom. The optional experimental D3D11VA path handles eligible 10-bit HEVC in P010 on Windows, with software fallback on startup failure.
- Media prepares loop frames ahead of time during free playback, trimmed playback and following a clock or clip audio. Free playback resets its timing after long stalls. Ping-pong recycles evicted preview buffers without reserving mapped upload slots.
- Enable GPU profiling in Format Master to compare decoded and uploaded fps per Media module. Check skipped publications and average pipe read time independently of graph fps.
- Recorder has a scalar parameter comparison fallback on targets without SSE. This Windows release does not include a macOS build.

No patch migration is required from 0.9.8.

## v0.9.8 · Plate

The new 8 HP Plate labels a row and previews a video signal. Connect IN at the bottom. Portrait and landscape frames share a fixed jack position. Double-click the picture for fullscreen. Existing patches need no migration.

## v0.9.7 · Playback and recording

- Fast Blur and Filter reuse temporary textures by size and format. Mixing resolutions no longer reallocates them every frame. Empty video inputs skip repeated cable searches until the patch changes. Scatter and Vector Scope share shader programs.
- Recorder copies mapped export frames on the encoding thread. It compares parameters in groups of four on every audio sample, including changes that last a single sample.
- Media can decode large RGB frames directly into persistent OpenGL upload buffers. FFmpeg prepares large high-depth frames as RGBA16. A six-slot CPU pool grows on demand and uses extra storage when retained frames occupy all six slots.
- In Format Master, enable **GPU profiling** and reopen the menu to see mapped frames, CPU pool use and misses. Pattern shows **Live 1/2** beside the preview size when **Half-size live canvas** is enabled. Offline output keeps its selected size.

No patch migration is required from 0.9.6.

## v0.9.6 · Rendering and performance

- Recorder overlaps GPU readback, frame packing and FFmpeg encoding. Export keeps video frames and stereo samples in order. Cancel discards the unfinished file.
- Format Master reports GPU time per module, upstream work, frame intervals, render texture estimates and the export queue. Right-click to try a half-size live canvas, specialized shaders or paired FM scans.
- Video to Signal keeps direct readback by default. Async readback can add one or more updates of latency. Media can optionally decode tagged limited-range BT.709 4:2:0 clips on the GPU. Chroma interpolation may differ from FFmpeg.
- Video modules share shader programs, reuse temporary buffers and skip unchanged passes in supported chains. Vector Scope batches geometry. Transfer Function reads its histogram asynchronously.

No patch migration is required from v0.9.5. The plugin slug, port IDs, control IDs and default project resolution are unchanged.

## v0.9.5 · Media audio and playback

- Patch Media L and R for stereo or POLY for up to eight channels from the first audio track. Install FFmpeg and ffprobe on Windows. The audio decoder starts when you connect an audio output.
- Enable LOOP and select Ping-pong loop in the context menu. One clock interval of the selected pulse count covers one direction. For reverse playback, set IN above OUT.
- Recorder can capture Media frame choices and blends. Connect L and R separately for audio. Takes reference the originals. Keep them unchanged at their recorded paths for offline rendering.
- Updated the Media chapter with new Light and Dark panels and interactive audio markers.

Media still occupies 16 HP. The video output keeps ID 0, and the three audio outputs follow it. Existing patches retain their wiring and default to ordinary looping. No migration is required from v0.9.4.

## v0.9.4 · Theia Bridge

The experimental bridge now works in both directions with Theia 2.1.0 and 2.0.0 on Windows. It checks Source and Output independently instead of requiring a specific version number. Other versions are untested. Save a copy first. A change to Theia or Rack can still freeze the image or crash Rack.

Connect VIDEO OUT to Video Send to publish Theia Output over Spout. See [Theia and Spout](https://rewired.github.io/signal-cult-video-vcv/#theia). No patch migration is needed from v0.9.3.

## v0.9.3 · Plugin author

The Rack manifest now lists Signal Cult as the author. Module IDs, controls and patch compatibility are unchanged from v0.9.2.

## v0.9.2 · Windows build, verification and licensing

Signal Cult Video now uses [GPL-3.0-or-later](LICENSE), matching Signal Cult Audio and Link. [Music, musical sequences and recordings](NOTICES.md#music) remain excluded.

Shader sources now compile separately from the Rack modules. CV controls have their own header. Windows builds check the plugin, resolution parsing and the offline renderer. The source tree includes isolated Take Lab and graph renderer tests. The distributed plugin still contains 45 modules. Git LFS stores the original capture archive and three tutorial films. The visual manual includes the Signal Cult project index.

No module IDs, controls or patch wiring changed from the previous release. Patches from before Audio 0.0.9 or Video 0.9.1 still require the migration below.

## v0.9.1 · Plugin ID migration

**Breaking change.** Signal Cult Audio now uses `SignalCultAudio` (formerly `DriftLab`) and Signal Cult Video uses `SignalCultVideo` (formerly `SignalCult`). Module IDs, wiring and parameter numbers stay the same. A patch with the old IDs needs the old plugins until converted.

1. Back up your patches and module presets. Install the new builds of both plugins if your patch uses both.
2. Extract the Patches ZIP and open **Signal Cult Migration.html** locally. Select one or more original .vcv or .vcvm files and save each converted copy. Keep external media next to the patch as before.
3. Open the copy in Rack and check the modules and wiring before saving. For presets, use the new module's Load preset command. Keep the old builds until you have checked all copies. Do not save an original with missing modules.

## v0.9.0 · Live video connections

**Windows x64 · VCV Rack 2.6.6 · Plugin version 2.0.9.0**

- Video Send and Video Receive share live video and alpha over Spout. The Windows runtime is bundled.
- The 14 HP Theia Bridge sends and receives live RGB with the unmodified VCV Library build of Theia 2.0.0. This experimental adapter depends on the display implementation. Updates can break it or cause a crash. Save a copy before testing. Offline rendering and Recorder capture through the bridge are unsupported.
- Tape Loop demonstrates both directions. Existing released patches need no migration. For earlier private prototypes, rebuild the connection with one Bridge between Output on the left and Source on the right. Do not load old prototypes wired to nonexistent Theia Output jacks.

## v0.8.0 · Offline recording

**Windows x64 · VCV Rack 2.6.6 · Plugin version 2.0.8.0**

- Recorder now occupies 12 HP and captures performance takes only. All four jack IDs are unchanged. Existing patches retain their cables. Previous live encoding, SSD buffer and local Recorder format controls are retired. Use an active Format Master and check Output before your first take. Older Recorder parameters are ignored.
- Set the project folder, preview size and rate, output format, after-stop action and trigger mode on Format Master. Choose Save and render for automatic export. Older .sctake recordings retain their stored frame rate.
- External CV and stereo audio are captured at sample rate. Start at reset for feedback. Media inputs and historical Take Lab files are unsupported.

## v0.7.2

**Windows x64 · VCV Rack 2.6.6 · Plugin version 2.0.7.2**

- Format Master now marks Signal Cult video connections with a black center line and one to four white bands on each plug. **Digital video cables** defaults to on, including in existing patches. Turn it off in the active Format Master's context menu to restore Rack's display. The patch remembers this choice and keeps the original cable colors.
- The visual manual includes a cable legend and new Rack screenshots for Pattern, Time Field and Join. Wireworks draws bundled cables itself. Release the bundle to see the markings again.

- Public patches open without a selected audio device. Choose your stereo output in Audio 2 and press RUN. Drum Visuals now sends its mono mix to both channels and uses MindMeld PatchMaster, VCV Free and stoermelder PackOne for transport and navigation.

- All 50 example patches now include PackOne GLUE and GOTO. In the module examples and SDF workshop, Shift+1 jumps to the monitor and Shift+6 to the featured control. Existing music video shortcuts are unchanged. Download the updated patches to use these labels and jumps.

## v0.7.1

**Windows x64 · VCV Rack 2.6.6 · Plugin version 2.0.7.1**

- Labyrinth takes Fractal through a looping 24-point route with a moving light and continuous camera orientation.
- Explore ten fractal families in Fractal or combine two of fifteen solids in Distance Field 3D. Both renderers share camera paths, adjustable internal resolution, seven video outputs and 48 CV inputs each.
- Blur video with five CV controls, a wet mask and adjustable working resolution in Fast Blur.
- The manual includes 25 animated studies, two camera demonstrations, three more example patches and a panel guide for each new module.

## v0.6.1

**Windows x64 · VCV Rack 2.6.6 · Plugin version 2.0.6.1**

- Right-click any of the 39 modules and choose **Manual**, or hover over the module and press **Ctrl+F1** to open its chapter.
- [Open the online manual](https://rewired.github.io/signal-cult-video-vcv/) and follow the new YouTube links to [Blacker Vespers](https://youtu.be/p4tpD6cu3o8) and [Druckkammer](https://youtu.be/Yor1v_KSNAs) (flashing images).
- The offline manual and 46 example patches are available below.

In Rack, choose **Help → Open user folder**. Close Rack, copy the new `.vcvplugin` file into `plugins-win-x64` and restart. This update changes the plugin manifest and documentation. The audio and video processing code is unchanged.


## v0.6.0

First public release of Signal Cult Video for VCV Rack. **Windows x64 only**, tested with Rack 2.6.6. The plugin manifest uses version 2.0.6.0.

### Video synthesis and performance

- Build a signal chain with 39 modules, from procedural noise and signed distance fields to layered compositing and feedback.
- Patch external effects into the feedback loop, shape its mask and choose a blend mode.
- Drive color stops with separate Color Sources and control parameter range, polarity, depth and offset with CV.
- Display audio with Vector Scope or convert between video and Rack signals.

### Recording

- Capture stereo audio alongside video. Use ProRes 4444 or FFV1 for transparency.
- Preserve audio timing after a buffer overflow by inserting silence at the gap and showing a warning.
- Stop stalled encoder writes after a timeout. Recording requires FFmpeg on the Windows PATH.

### Documentation

- Explore 46 example patches and 13 tutorials in the offline visual manual.
- Play Blacker Vespers and Druckkammer with stereo Recorder connections and follow scene markers on YouTube. **Druckkammer contains flashing images.** The music patches require additional plugins.

### Known limitations

- Rendering speed depends on the patch, resolution and hardware. Recorder reports repeated frames when it cannot sustain the selected frame rate.
- No macOS or Linux build is included.


### Migration from pre-release patches

Rack may report missing modules in patches saved before the module IDs changed. Replace the affected modules and reconnect their cables using the bundled examples as a reference. The current IDs are `Coordinates`, `TransferFunction`, `FieldOscillator`, `ColorSynth`, `DistanceField`, `Noise`, `VectorScope` and `InterferenceField`.
