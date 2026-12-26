# Signal Cult for VCV Rack · Project guide

[Signal Cult home and downloads](https://docs.signal-cult.works/) · [Deutsch](PROJECT.de.md) · [Repository overview](../README.md)

The [combined manifest](../plugin.json) lists **80 modules** in Signal Cult 2.2.1 across Audio (7), Video (69) and Link (4). The [Patchport manifest](../patchport/plugin.json) lists four independent modules in Patchport 2.0.42. These versions describe the sources. Check your installed version before using an example.

## 1. What a patch does

Signal Cult brings sequencing, sound processing, image synthesis and networked control into the same Rack patch. A cable can carry a note, a timing pulse or an entire image depending on its ports. The useful connection between sound and picture is often a shared event. A downbeat can change both a sequence and a group of image parameters.

| Area | Role | Typical destination |
|---|---|---|
| [Audio](https://docs.signal-cult.works/audio/) | Drift writes patterns. Score Studio edits phrases and rhythms. Filter Cult processes sound. | Patch pitch and gates into a voice, then route its audio through the filter to Audio 2. |
| [Video](https://docs.signal-cult.works/video/) | Sources feed effects, layers and output. Format Master sets the project context. | Monitor for preview, Recorder for a take, Video Send for another application. |
| [Link](https://docs.signal-cult.works/link/) | A session connects Rack instances. Banks carry polyphonic control signals. | Receive drives local instruments or visual controls on the other computer. |
| [Patchport](https://docs.signal-cult.works/patchport/) | Optional Windows VST3 host with a matching isolated worker. | Notes and parameter CV enter the host. Stereo and additional buses return to Rack. |

**Read the panel.** Inputs generally sit on the left and outputs on a contrasting area on the right. Drag a knob centre vertically to change its saved base value. Drag its ring to change Influence from −100% to +100%. Negative values invert modulation. With CV connected, the arc shows the range and the dot shows the result. The pointer keeps showing the base value.

**Follow the data.** Shape → Array → Vector Style → Vector Render → Monitor keeps objects editable until Vector Render produces pixels. To apply a colour effect, insert Grade after the render. To change the spacing, edit Array upstream. DIST stores signed distances, MASK controls coverage and CHANNEL carries an individual component. A VEC scene carries geometry and attributes.

**Try a timed change.** In [Track to Picture](scenes/TUTORIAL.md), use Shift+1 for transport and Shift+5 for Scenes. Start RUN and watch the rings turn into stripes. The patch is silent. Picture to Track reverses the direction of control. The Blend+ example fades the stripes in over two beats. Use a common external clock and reset for exact boundaries.

## 2. Complete module catalogue

The tables group modules by practical use. Names and IDs follow the two package manifests. In particular, Theia Bridge is saved as `Splice`. The three Plates have distinct IDs. See the [Score manual](https://docs.signal-cult.works/audio/score/) for Score Studio.

### Audio · 7

| Module | Patch ID | What it does |
|---|---|---|
| **Drift** | `Drift` | Eight melodic tracks with call and response, chord progressions, scene chains and step editing. |
| **Filter Cult** | `FilterCult` | Polyphonic stereo filter with 81 models, tagged lists and transitions for each step. |
| **Filter Control** | `FilterControl` | Place this 8 HP expander to the left of Filter Cult. Select steps via CV, STEP and RST and modulate A–D. |
| **Score** | `Score` | Capture phrases and edit notes and rhythms in Score Studio. |
| **Score In** | `ScoreIn` | Left expander with two polyphonic note inputs, eight CV inputs and eight gates. |
| **Score Out** | `ScoreOut` | Right expander with four polyphonic note groups, eight CV outputs and eight triggers. |
| **Plate 4P** | `Plate4P` | 4 HP editable row label with row selection and navigation. |

### Video · Project, monitoring and live exchange

| Module | Patch ID | What it does |
|---|---|---|
| **Format Master** | `FormatMaster` | Project folder, preview, offline output, recording controls, media sizing and clip clock. |
| **Monitor** | `Monitor` | Aspect-correct video preview. |
| **Recorder** | `Recorder` | Capture performance takes and render video offline using Format Master settings. |
| **Video Send** | `VideoSend` | Share live video via Spout on Windows, Syphon on macOS or PipeWire on Linux. |
| **Video Receive** | `VideoReceive` | Receive live video via Spout on Windows, Syphon on macOS or PipeWire on Linux. |
| **Theia Bridge** | `Splice` | Experimental live RGB bridge tested with Theia 2.0.0 and 2.1.0. Place Output on the left and Source on the right. |
| **Plate 8P** | `Plate8P` | 8 HP row label with adaptive video preview and fullscreen view. |

### Video · Sources and synthesis

| Module | Patch ID | What it does |
|---|---|---|
| **Pattern** | `Pattern` | GPU video pattern generator. |
| **Color Source** | `ColorSource` | Solid 16-bit RGBA video from RGB, CIELAB, HSV or HSL with per-channel CV and alpha. |
| **Media** | `Media` | Play video, GIF, raster and SVG files with CV transport, stereo audio and up to eight polyphonic audio channels. |
| **Noise** | `Noise` | 21 textures including simplex, curl and Gabor with loopable motion, domain warp and tiling. |
| **Coordinates** | `Coordinates` | Cartesian, polar, logarithmic and kaleidoscopic coordinates with perspective and tiling. |
| **Field Oscillator** | `FieldOscillator` | Morph waves, audio and image wavetables with detuned voices, RGB phases and video modulation. |
| **Interference Field** | `InterferenceField` | Combine two wave fields with phase offsets, interference and beat output. |
| **Broken FM** | `BrokenFM` | Spatial PM and FM with carrier instability, signal feedback and phosphor afterglow. |
| **Vector Scope** | `VectorScope` | Polyphonic XYZ scope with internal oscillators, 3D rotation and phosphor trails. |
| **Reaction Diffusion** | `ReactionDiffusion` | Grow Gray-Scott patterns with image seeds, triggered injection, masks and vector advection. |

### Video · Masks, distances and light

| Module | Patch ID | What it does |
|---|---|---|
| **Key** | `Key` | Create a soft luminance mask. |
| **Distance Transform** | `DistanceTransform` | Convert luminance or alpha into a distance field, edges and surface normals. |
| **Distance Field** | `DistanceField` | Morph and combine 37 shapes with signed distance, contours and asymmetric feathering. |
| **SDF Boolean** | `SdfBoolean` | Combine four signed distance fields, fit their contour and transform the result. |
| **Flow Field** | `FlowField` | Generate animated vector fields or derive directions from image gradients, contours and angle maps. |
| **Islands** | `Islands` | Track connected mask regions and generate IDs, random values, colors, area, centroids, local UV, gradients and edges. |
| **Relief** | `Relief` | Light height maps or RGB normals with separate diffuse, specular and shading passes. |

### Video · Position and repetition

| Module | Patch ID | What it does |
|---|---|---|
| **Transform** | `Transform` | Rotate, zoom, shift and mirror a video frame. |
| **Warp** | `Warp` | Ten displacement modes with vector maps, contour flow and chromatic dispersion. |
| **Scatter** | `Scatter` | Repeat an RGBA image from a regular grid to random placement with variable size and rotation. |
| **Tile Sampler** | `TileSampler` | Repeat a source on a grid with per-tile scale, rotation, density, color, mask and flow maps. |

### Video · Mixing, channels and colour

| Module | Patch ID | What it does |
|---|---|---|
| **Blend** | `Blend` | Compact A/B fader with eleven blend modes, mix CV and a luminance mask. |
| **Blend+** | `BlendPlus` | Eight-layer RGBA mixer with two group buses, layer and group inserts, direct outputs and opacity CV. |
| **Split** | `ChannelSplit` | Split video into RGB, CIELAB, HSV or HSL plus alpha. |
| **Join** | `ChannelJoin` | Combine RGB, CIELAB, HSV or HSL plus alpha into one video signal. |
| **Color Synth** | `ColorSynth` | Route video or RGBA into HSV, HSL, RGB or Lab with per-channel shaping and alpha output. |
| **Grade** | `Grade` | Black and white, hue, saturation, contrast and inversion with CV. |
| **Curves** | `Curves` | Shape-preserving RGB, red, green, blue and alpha curves with mix CV. |
| **Transfer Function** | `TransferFunction` | RGB transfer functions, editable curves, quantization and live output histogram. |
| **Color Ramp** | `ColorRamp` | Map video levels to editable RGBA stops or a procedural cosine palette. |
| **Video Quantizer** | `VideoQuantizer` | Quantize RGB, luminance or a single channel into 2 to 64 levels with three output ranges. |

### Video · Filtering, time and signal damage

| Module | Patch ID | What it does |
|---|---|---|
| **Filter** | `Filter` | Gaussian blur, sharpen, Sobel, high pass, emboss and median filtering. |
| **Fast Blur** | `FastBlur` | Variable-radius GPU blur with independent axes, rotation and a wet mask. |
| **Pixelate** | `Pixelate` | Square or rectangular mosaic with rotated grid, scroll and alpha-aware sampling. |
| **Composite** | `Composite` | PAL and NTSC composite video simulation with chroma delay and signal interference. |
| **Feedback** | `Feedback` | Rotating video feedback with decay. |
| **Time Field** | `TimeField` | Time-map delay, slit scan, RGB offsets, freeze and feedback. |
| **Raster Rupture** | `RasterRupture` | Directional raster damage, toner, Xerox memory and nine independent video-mask routes. |
| **Grid Rot** | `GridRot` | Cell damage, moving clusters, fracture, infection and 13 spatial and temporal operators. |
| **Bucket Rot** | `BucketRot` | 64-stage clocked video delay with packet damage, independent waves and feedback. |
| **CRT SIM** | `CrtSim` | Independent CRT and pixel stages with phosphor masks, analog signal damage and 26 factory looks. |

### Video · Between pictures and voltage

| Module | Patch ID | What it does |
|---|---|---|
| **Video to Signal** | `VideoToSignal` | Scan video to output CV, audio or a synchronized pixel stream. |
| **Signal to Video** | `SignalToVideo` | Turn CV and audio into grayscale video or reconstruct a pixel stream. |

### Video · Vector graphics and typography

| Module | Patch ID | What it does |
|---|---|---|
| **Shape** | `VectorShape` | Generate vector circles, rectangles, triangles, polygons, stars, rings, rounded rects, lines, arcs and crosses. |
| **Text** | `VectorText` | Shape editable text into vector characters, words, lines or blocks. |
| **Text Cue** | `TextCue` | Expander for Text: dock on the left to drive lines from .lrc lyrics, .srt subtitles or triggers with TRIG, PROG and ACTV outputs. |
| **SVG** | `VectorSvg` | Load and morph embedded SVG keyframes into vector scenes with CV-controlled geometry, fills and strokes. |
| **Array** | `VectorArray` | Instance a vector scene on a grid, line or ring. |
| **Vector Merge** | `VectorMerge` | Combine up to four vector scenes in painter's order with per-layer gates and a layer attribute. |
| **Vector Select** | `VectorSelect` | Drive per-object vector selection by range, step, random, wave, radial distance or video mask. |
| **Vector Transform** | `VectorTransform` | Shift, rotate, scale and skew vector objects with CV and attributes. |
| **Vector Style** | `VectorStyle` | Style per-object vector fill, opacity and strokes with CV and attributes. |
| **Vector Render** | `VectorRender` | Rasterize vector objects to RGBA video, coverage mask, object ID and signed distance passes. |

### Video · 3D and programmable images

| Module | Patch ID | What it does |
|---|---|---|
| **Fractal** | `Fractal` | Explore ten raymarched fractals with CV camera motion and seven render passes. |
| **Distance Field 3D** | `DistanceField3D` | Combine two 3D primitives with Boolean operations, smooth blends and extrusion. |
| **Mesh** | `Mesh` | Load static or animated GLB models with PBR, skinning, morph targets, CV playback, video modes, render passes and 1-frame feedback. |
| **Mesh CV** | `MeshCV` | Expander for Mesh: dock on the right for CV control of clip, part, polyphonic morph targets, displacement, emissive, explode, FOV and 3D slice. |
| **Shader Cult** | `ShaderCult` | Custom Shadertoy-compatible GLSL studio with 2-pass Buffer A, 4 video channels, 8 CV controls, live .glsl hot-reload, CV outputs and stereo GPU sound. |
| **Shader Cult CV** | `ShaderCultCV` | Chainable expander for Shader Cult (up to 4 units): +8 CV inputs (iParam[8..39]) and 8 smoothed shader CV outputs per bank. |

### Video · Scene recall

| Module | Patch ID | What it does |
|---|---|---|
| **Scenes** | `Scenes` | Eight pads that store and recall knob settings across the video patch, with fades, clocked changes and scene CV for Drift. |
| **Scenes + 8** | `ScenesPlus` | Expander for Scenes: dock on the right for eight more pads. Combine with other Scenes expanders. |
| **Scenes + 16** | `ScenesPlus16` | Expander for Scenes: dock on the right for sixteen more pads with their own polyphonic gates. Combine with other Scenes expanders. |

### Link · 4

| Module | Patch ID | What it does |
|---|---|---|
| **Session** | `Session` | Connect encrypted polyphonic sessions and optionally share tempo and transport. |
| **Send** | `Send` | Send CV, pitch, gates or triggers with up to 16 voices per input. |
| **Receive** | `Receive` | Route eight polyphonic inputs from remote SEND banks with independent mutes. |
| **Plate 2P** | `Plate2P` | 2 HP spacer with a customizable accent line. |

### Patchport · 4

| Module | Patch ID | What it does |
|---|---|---|
| **Patchport** | `PluginHost` | Isolated stereo VST3 host with polyphonic CV note input. |
| **Patchport CV In** | `CVSidecar` | Eight CV inputs for Patchport. |
| **Patchport Audio Out** | `AudioOut` | Eight assignable L/R pairs for additional VST3 audio buses. |
| **Patchport Trigger Notes** | `TriggerNotes` | Converts polyphonic triggers to per-channel notes and polyphonic gates. |

## 3. Tools and working files

Paths start at the repository root unless marked as workspace paths. This inventory covers authoring, performance, documentation, distribution and testing. It leaves out native compilation and build chains.

| Task | Tools and result |
|---|---|
| Exchange Drift material | [drift_midi.py](../audio/tools/drift_midi.py) exchanges one four-bar block of written steps with a Standard MIDI File using mido and zstandard. Use a fresh output. `arrangements.py` reconstructs three historical arrangements from Velvet Relay wiring. |
| Explore Score | In `audio/tools/`, `score_demo.py` builds a lab, `score_drift.py` a stopped comparison, `score_ensemble.py` an audiovisual ensemble and `score_keynote.py` keyboard-controlled rigs. [Score notes](score/README.md) explain the experiments. |
| Generate examples | [Scenes generator](scenes/generate.py) produces three teaching patches. In `link/patches/LAN16/`, `generate.py` creates the LAN examples and `package.py` bundles them. |
| Work with images | `video/tools/sigil.cjs` writes a GLB model, `mesh_preview.cjs` previews meshes and `stage.py` prepares a local source snapshot. [Renderer notes](../video/tools/Renderers.md) cover graph capture, take replay and FFmpeg/ffprobe checks. |
| Verify video | In `video/tests/`, `check_graph.py`, `check_take.py`, `check_recorder_take.py`, `check_audio.py` and `check_export.py` examine different stages. Separate Rack scripts exercise vector, SVG, mesh, shader, tile and live-sharing paths. |
| Connect systems | On a private LAN use Session, Send and Receive. The optional [desktop bridge](../link/internet/README.md) runs beside each Rack instance for WebRTC or direct TCP. It carries controls. Audio, video and Ableton Link clock sync stay outside that route. `link/tests/` covers processes and transport. |
| Check delivery | `tools/check_panel_controls.py` audits the control inventory. `shared/kit/check_licenses.py` checks licensing. `verify.py` and `tools/compare_packages.py` support package verification and comparison. |

### Patch and media conventions

Use one Inklen Cable Colour Key at the far left with a 1 HP gap. Its nine colours in order are red for audio, yellow for pitch, green for other CV, blue for timing, magenta for images, charcoal for masks, orange for distances, light grey for channels and turquoise for vectors. Stoermelder GLUE names roles such as “Cyan fill”. GOTO bookmarks the transport or monitor at Shift+1 and useful destinations on the remaining keys. Preserve decimal tokens in label geometry and zoom. The shared `rack_json.js` and `composition_patch.py` support patch exchange.

Save transport patches stopped at the beginning with reset released. Keep public Audio 2 outputs connected to channels 1 and 2 with no device selected. Keep personal hardware settings in a separate copy. Reopen the actual download in Rack and check timing, labels, navigation and missing dependencies. Older beta files may need rebuilding. Preserve originals.

## 4. How a manual is made

1. **Find the source.** [Drift](../audio/docs/drift/manual.json), [Score](../audio/docs/score/manual.json) and [Filter Cult](../audio/docs/filtercult/manual.json) have separate configurations. Plate 4P lives on the Audio overview at `#plate`. [Video](../video/docs/manual.json), [Link](../link/docs/manual.json) and [Patchport](../patchport/docs/manual.json) each have a product configuration. Score also has [development documents](score/PLAN.md).
2. **Author in English first.** Give each page a stable ID, a title and a task. Explain signal type, units, range and visible result. For example, the Video entry `mp4` points via `bodyFile` to [the export guide](../video/docs/guides/mp4.html). Edit that source to change the instructions. Keep existing fragments when translating.
3. **Prepare the assets.** Capture readable Rack panels in both themes. Keep the connected overview separate. Pair numbered markers with descriptions and a short exercise. Link uses `link/docs/capture.ps1`. Video stores individual PNG, WebP and WebM files in Git LFS under `video/docs/captures/`. Pull the actual files before generating pages. The kit also supplies SVG and tour panel utilities.
4. **Assemble content.** A configured `prepareContent` script can add pages and data before rendering. Video uses `prepare.py`, `navigation.py` and `render_guides.py`. Extend behaviour through `hooks.js` and `window.SCManual.registerPageHook`. Drift's Melody Lab uses `audio/docs/drift/lab.js`. Keep shared search, zoom, themes and marker navigation in the kit.
5. **Generate both editions.** [build_manual.py](../shared/kit/docs/build_manual.py) uses `shell.in.html`, `manual.css`, `manual.js` and shared assets. Audio and Video have product wrappers. The web edition separates assets under each product's `_site/`. Offline HTML embeds assets for local use. Keep the two Audio files together.
6. **Test both editions.** [local_manuals.py](../tools/local_manuals.py) coordinates generation and Playwright checks. Test at 390 and 1440 px, switch themes, click labels and markers in both directions, zoom and search. Disconnect the network for an offline test. Check downloaded patches in Rack. See the [template guide](../shared/kit/guidelines/DOCS-TEMPLATE-GUIDE.md).

### Local commands

Use PowerShell at the repository root with Python 3.10+, Pillow, Node.js 20+, Playwright, Chromium and Git LFS. See the [Pages prerequisites](../tools/PAGES.md) for additional media and site dependencies. The commands below are a reference and can refresh generated files.

```powershell
$env:NODE_PATH = (Resolve-Path ../tools/browser-testing/node_modules).Path
git lfs pull
python tools/local_manuals.py --check video
python tools/local_manuals.py --check
python tools/local_manuals.py --check --full
```

The first Python command limits the run to Video. The next checks all products. The final variant clicks every marker across targets and viewports. For a quick generation pass use `--web-only` or `--offline-only` without `--check`.

| Product | Local offline files |
|---|---|
| Audio | Keep `audio/Drift.html`, `audio/Score.html` and `audio/FilterCult.html` together. |
| Video | `video/Signal Cult - Visual Manual.html` |
| Link | `link/Signal Cult Link.html` |
| Patchport | `patchport/Patchport.html` |

## 5. From landing page to release

[products.json](../shared/kit/docs/products.json) supplies product identities, accents and links. In `shared/`, `python build_site.py --combined --site _site --sync-root` combines these with `index.in.html`, `site.base.css` and `kit/docs/tokens.css`. The [3D tour](../shared/README.md) uses `tour/build.cjs`, `tour/generate-patina.cjs` and `tour/check.cjs`. Static chapters cover reduced motion or unavailable WebGL. See the [shared website components](../shared/kit/website/README.md) for navigation and downloads.

**Working files and committed sources differ.** Local manual checks include edits. The combined Pages build reads committed HEAD by default. From the repository root run the following after reviewing and committing the intended sources.

```powershell
python tools/pages.py build
python tools/pages.py check
python tools/pages.py publish --dry-run
python tools/pages.py preview
```

Open [the preview](http://127.0.0.1:8765/) and restart it after rebuilding. Check chapter links, language, downloads and the return to the home page. The dry run leaves the site unpublished. Only a separately authorised deployment updates `published-site` with the verified static files, CNAME and .nojekyll. Keep offline books out of Pages.

For distribution, group examples, corresponding offline manuals and `signal cult.vcvm` in the relevant archives. Extract and compare the files, verify checksums and test links. Patchport has its own [downloads](https://docs.signal-cult.works/patchport/download/) and matching `vst-worker.exe`. A Library submission is a separate step for the combined plugin.

**Local workspace.** Outside the repository, `tools/browser-testing` holds browser dependencies, `tools/landing-build` supports tour generation and `tools/rack-layout-exporter` supports panel work. From the workspace root, `python production/signal-cult-3d/viewer/serve.py` serves the standalone viewer. `production/Masters/` holds final exports and `production/yt-material/thumbnail.cjs` creates covers using FFmpeg and ImageMagick. Use the final Resolve export for chapter times and end screens. Keep production inputs separate from public examples.
