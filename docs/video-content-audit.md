# Video manual content audit

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Video manual](https://docs.signal-cult.works/video/)

Snapshot of `5d000e1530cc12b78150826d432bbf1639083e81`. This inventory covers the Video manual. Audio chapters are destinations for related reading. The assignments describe editorial ownership for a pilot and leave navigation, files and addresses unchanged.

## Why the count changed

The first parent of the merge reproduces **89 page IDs** when counting the four Quick start jump targets and the credits page. The merge adds three panel tours. Counting visible sidebar chapters alone gives 84 before and **87 now**. Keep the hidden destinations reachable without promoting them to sidebar chapters.

| Primary area | First parent | Snapshot | Visible now |
| --- | ---: | ---: | ---: |
| Foundations | 4 | 4 | 1 |
| Modules | 66 | 69 | 69 |
| Workshops | 17 | 17 | 16 |
| Technical reference | 2 | 2 | 1 |
| Total | 89 | 92 | 87 |

All rows below use the existing case-sensitive Video fragment. Read the inventory without the three rows marked **new** to recover the earlier set. One row owns each destination. Related topics, examples and search terms can lead to it from multiple places.

**Source trail.** [The configuration](../video/docs/manual.json) supplies three pages. [The preparer](../video/docs/prepare.py) combines 42 [chapter records](../video/docs/chapters.txt) with 27 custom tours and checks the [Video manifest](../video/plugin.json). [The hooks](../video/docs/hooks.js) insert those tours, Theia and Spout, ten [guided exercises](../video/docs/tutorials/guides.json), four other tutorials and four hidden anchors. [The shared runtime](../shared/kit/docs/manual.js) adds hidden credits from the [shell](../shared/kit/docs/shell.in.html). Count the resulting IDs once, regardless of language, panel state, marker, gallery item or patch count. The [combined manifest](../plugin.json) registers Video Plate as `Plate8P` and Theia Bridge as `Splice`. Their chapter addresses remain `#Plate` and `#Splice`.

## Foundations

| Fragment | Subject | Editorial boundary |
| --- | --- | --- |
| `#start` | Quick start & CV | Orient readers to installation, project setup, signal types, cable colours and sleeves. Point to the first patch and the task overview. |
| `#locks` | Parameter locks, hidden | Explain what survives a reload and what a reset clears. Link from effects with many controls. |
| `#cv` | CV modulation, hidden | Explain base value, signed depth and control assignment once. Leave supported destinations on each panel. |
| `#fields` | Spatial modulation, hidden | Contrast one CV value with a field sampled across the image. Link to Coordinates for examples. |

Keep the distinctions between IMAGE, MASK, CHANNEL, DIST and VEC here. Show why a grayscale preview can represent coverage, one colour component or a signed quantity. Introduce object attributes before rasterization and explain when a Rack voltage needs a converter. Keep exact cable and timing tables in Technical reference.

## Modules

Use **Modules → Video → panel** for direct lookup. The task headings below belong on the Video overview. Each row gives the printed or browser name, the signal or control involved and the reason to choose it. Secondary uses belong in comparisons and workshop links. Keep one panel tour, parameter and port list, observable exercise and example destination per model.

### Set up and cue a performance

| Fragment | Module | Typical use |
| --- | --- | --- |
| `#FormatMaster` | Format Master | Set project storage, preview cadence, output format and recording policy for all Recorders. |
| `#Scenes` | Scenes | **New** · Store, learn and fade between video settings. Coordinate recalls with clock, gates or section CV. |
| `#ScenesPlus` | Scenes + 8 | **New** · Add eight recall pads to Scenes using the right expander connection. |
| `#ScenesPlus16` | Scenes + 16 | **New** · Add sixteen pads with local polyphonic gate input and active-pad output. |

### Generate images and modulation

| Fragment | Module | Typical use |
| --- | --- | --- |
| `#Pattern` | Pattern | Start with moving test geometry for a picture, mask or displacement map. |
| `#ColorSource` | Color Source | Generate one RGBA colour with CV control for a background or palette stop. |
| `#Coordinates` | Coordinates | Generate related position and phase maps around one origin. |
| `#Noise` | Noise | Choose monochrome or colour textures, including cellular and periodic patterns. |
| `#InterferenceField` | Interference Field | Combine two wave fields to expose slower beats. |
| `#FieldOscillator` | Field Oscillator | Morph scan-locked waves or scan an image or live audio buffer. |
| `#FlowField` | Flow Field | Generate directions or derive them from image gradients for advection. |
| `#ReactionDiffusion` | Reaction Diffusion | Grow evolving patterns from seeds, triggers and a flow field. |
| `#ShaderCult` | Shader Cult | Write custom GLSL using image channels, a buffer pass and CV. |
| `#ShaderCultCV` | Shader Cult CV | Expand Shader Cult with more CV inputs for indexed shader parameters. |

### Bring in media and live pictures

| Fragment | Module | Typical use |
| --- | --- | --- |
| `#Media` | Media | Play a file, hold a still or scan a clip with CV. Route its audio separately. |
| `#VideoReceive` | Video Receive | Subscribe to another application's live video stream. |
| `#Splice` | Theia Bridge | Exchange live RGB with adjacent Theia modules. See the live recording guide. |

### Build masks, surfaces and 3D scenes

| Fragment | Module | Typical use |
| --- | --- | --- |
| `#Key` | Key | Threshold image brightness into a mask for a cutout or wipe. |
| `#DistanceField` | Distance Field | Construct 2D shapes and expose contours, masks and signed distance. |
| `#DistanceTransform` | Distance Transform | Derive distance, edges and normals from an existing silhouette. |
| `#SdfBoolean` | SDF Boolean | Combine up to four DIST inputs and pass the result down a longer chain. |
| `#Islands` | Islands | Track connected mask regions and derive IDs, areas and centres. |
| `#DistanceField3D` | Distance Field 3D | Combine solids in 3D and use depth, normals or a mask downstream. |
| `#Fractal` | Fractal | Fly a camera through procedural fractals and reuse surface passes. |
| `#Mesh` | Mesh | Load and render a static or animated GLB scene. |
| `#MeshCV` | Mesh CV | Control Mesh clips, parts and morph targets from Rack CV. |
| `#Relief` | Relief | Light a height or normal map and take separate shading passes. |

### Compose vector artwork

| Fragment | Module | Typical use |
| --- | --- | --- |
| `#VectorText` | Text | Turn editable type into VEC objects grouped by character, word, line or block. |
| `#TextCue` | Text Cue | Advance Text from timed lyrics or subtitles via its left expander. |
| `#VectorShape` | Shape | Generate geometric VEC primitives. |
| `#VectorSvg` | SVG | Import paths and fills into a VEC scene. |
| `#VectorArray` | Array | Repeat VEC objects along a line, grid or ring. |
| `#VectorMerge` | Vector Merge | Stack up to four VEC scenes in painter's order with layer gates. |
| `#VectorSelect` | Vector Select | Choose objects by index, range or spatial pattern. |
| `#VectorTransform` | Vector Transform | Move, rotate, scale or skew objects with CV or attributes. |
| `#VectorStyle` | Vector Style | Set object fill, stroke and opacity before rendering. |
| `#VectorRender` | Vector Render | Convert VEC to an image, coverage mask, object ID or DIST. |

### Move, repeat and mix pictures

| Fragment | Module | Typical use |
| --- | --- | --- |
| `#Transform` | Transform | Reposition, mirror or resize an image in its frame. |
| `#Warp` | Warp | Bend pixels with maps or along a silhouette. |
| `#Scatter` | Scatter | Distribute image copies from an ordered array to a loose cloud. |
| `#TileSampler` | Tile Sampler | Drive scale, rotation, colour and density per grid tile with maps. |
| `#Blend` | Blend | Mix two images with one fader and optional mask. |
| `#BlendPlus` | Blend+ | Route eight layers through groups, inserts and separate outputs. |

### Filter and recolour

| Fragment | Module | Typical use |
| --- | --- | --- |
| `#Filter` | Filter | Blur, sharpen, emboss or extract edges from an image. |
| `#FastBlur` | Fast Blur | Soften along chosen axes with a rotatable kernel and wet mask. |
| `#Pixelate` | Pixelate | Reduce spatial detail to rectangular blocks. |
| `#VideoQuantizer` | Video Quantizer | Reduce value resolution to discrete RGB, luma or channel levels. |
| `#Grade` | Grade | Adjust contrast, hue and saturation while retaining alpha. |
| `#TransferFunction` | Transfer Function | Apply analytic or drawn mappings and inspect the output histogram. |
| `#Curves` | Curves | Draw smooth brightness and channel response curves. |
| `#ColorRamp` | Color Ramp | Translate a scalar field into an RGBA palette. |
| `#ColorSynth` | Color Synth | Route pictures into colour components with separate shaping. |
| `#ChannelSplit` | Split | Separate an image into colour channels and alpha. |
| `#ChannelJoin` | Join | Assemble channel images and alpha into one picture. |

### Work with history and signal damage

| Fragment | Module | Typical use |
| --- | --- | --- |
| `#Feedback` | Feedback | Return the previous output through a mask or external insert. |
| `#TimeField` | Time Field | Choose different moments per pixel with a time map. |
| `#BucketRot` | Bucket Rot | Tap a clocked 64-stage image delay and introduce packet damage. |
| `#GridRot` | Grid Rot | Spread faults through cells with spatial and temporal operations. |
| `#RasterRupture` | Raster Rupture | Tear raster bands or introduce toner and print memory with masks. |
| `#BrokenFM` | Broken FM | Modulate a carrier from brightness or edges for engraved lines. |
| `#Composite` | Composite | Simulate PAL or NTSC interference and colour bleed. |
| `#CrtSim` | CRT SIM | Combine pixel processing and a simulated phosphor display. |

### Connect pictures to Rack signals

| Fragment | Module | Typical use |
| --- | --- | --- |
| `#VectorScope` | Vector Scope | Draw oscillator figures or inspect polyphonic XYZ traces as an image. |
| `#VideoToSignal` | Video to Signal | Read brightness as CV, listen to a scanned row or transmit a raster with sync. |
| `#SignalToVideo` | Signal to Video | Turn voltage into a gray field or reconstruct a synchronized raster. |

### Inspect, share and record

| Fragment | Module | Typical use |
| --- | --- | --- |
| `#Monitor` | Monitor | Inspect a picture in Rack, at project pixel size or full screen. |
| `#Plate` | Plate | Label a row and keep a small adaptive video preview visible. |
| `#VideoSend` | Video Send | Publish a live picture to another application. |
| `#Recorder` | Recorder | Capture a take with stereo audio and render it using Format Master settings. |

## Workshops

Each row names one primary track and a few suggested discovery terms. The introductory exercise remains addressable inside Quick start. Audio-only exercises stay in Audio. None of these Video entries needs a second Audio copy.

| Fragment | Track | Exercise and entry point | Related terms |
| --- | --- | --- | --- |
| `#rings` | Getting started | Make moving rings, hidden within Quick start. Patch Pattern to Monitor and reverse Speed. | first patch, canvas |
| `#mp4` | Video | From performance to MP4. Capture with Recorder and export through Format Master. | take, stereo, FFmpeg |
| `#theia` | Video | Theia and Spout. Route Theia Bridge through Video Send to OBS on Windows. | live, capture |
| `#sdf` | Video | SDF Workshop. Build and combine distance fields across four patches. | masks, shapes |
| `#palette` | Video | Paint with voltage. Colour a grayscale field with Color Ramp. | gradient, CV |
| `#stencil` | Video | Mask a moving effect. Restrict Pixelate to a moving region. | mask, mix |
| `#refraction` | Video | Bend a grid like glass. Steer Warp with a silhouette. | displacement, edges |
| `#buses` | Video | Mix two video buses. Process Blend+ groups independently. | routing, layers |
| `#echoes` | Video | Process the echoes. Insert Pixelate in the Feedback return. | history, insert |
| `#time-scan` | Video | Scan through time. Drive two Time Field histories from one LFO. | delay, CV |
| `#vector-scope` | Audiovisual | Draw with sound. Compare pitch and phase in Vector Scope. | audio, XYZ |
| `#drum-visuals` | Audiovisual | Animate a drum beat. Use the same beat for sound and figures. | percussion, scope |
| `#scan-row` | Audiovisual | Turn rings into waves. Listen to Video to Signal and inspect the waveform. | sonification, scope |
| `#raster-blue` | Audiovisual | Invert the blue channel. Process an audio-rate raster and rebuild the picture. | sync, channels |
| `#blacker` | Audiovisual | Sequence a music video. Change a Drift velocity to fade the final Blend in Blacker Vespers. | arrangement, clock |
| `#druckkammer` | Audiovisual | Make mushrooms dance. Trigger the cap's spots with the hi-hat. | Drift, SDF, drums |
| `#labyrinth` | Audiovisual | Fly through a fractal. Tie camera movement to the musical arrangement. | Drift, Fractal, rhythm |

## Technical reference

| Fragment | Subject | Editorial boundary |
| --- | --- | --- |
| `#ffmpeg` | FFmpeg and ffprobe | Shared installation and checks for Media and Recorder. Keep the export walkthrough in Workshops and codec controls with Format Master. |
| `#credits` | Credits & licenses, hidden | Retain the shared legal destination via the existing credits link. This is a supporting reference, outside the chapter tree. |

Potential extractions from existing prose include a cable colour and sleeve key, signal ranges and a scanner/receiver timing table. These would serve multiple modules. Leave per-jack thresholds, parameter ranges, menu choices and failure messages on the applicable panel pages. No extra chapters are counted here.

## Where readers need a comparison

Explain each common principle once on the overview or in Foundations. Link the choices to their panel tours and the indicated exercise. Only combine references when the same parameter meanings, jack roles and operating sequence repeat unchanged across size or channel variants.

| Reader's goal | Deciding difference | Example |
| --- | --- | --- |
| Mix layers | Blend handles a pair. Blend+ adds groups, inserts and direct routing. Vector Merge retains editable objects. Composite simulates a broadcast signal. | Mix two video buses |
| Make a cutout | Key starts from brightness. Distance Transform starts from a silhouette. Distance Field builds geometry. SDF Boolean expects signed operands. Vector Render supplies both coverage and distance. | SDF Workshop |
| Place copies | Array preserves objects, Scatter repeats pixels and Tile Sampler uses per-tile maps. Transform moves a frame's contents, Vector Transform moves objects and Warp bends sampling coordinates. | Bend a grid like glass |
| Soften or simplify | Fast Blur offers directional blur. Filter also finds edges. Pixelate reduces spatial detail and Video Quantizer reduces tonal levels. | Mask a moving effect |
| Map colour | Grade adjusts balance. Use Curves to draw a response. Transfer Function also offers formulas and a histogram. Color Ramp assigns colours to levels. Split and Join expose individual wires for processing. | Paint with voltage or Invert the blue channel |
| Leave a trail | Feedback recirculates output. Time Field reads history by position. Bucket Rot selects a delay stage. Grid Rot confines faults to cells. | Process the echoes or Scan through time |
| Simulate damaged video | Composite models transmission, CRT SIM models the display, Raster Rupture tears bands and Broken FM modulates a carrier. | Compare the individual panel examples with the same source |
| Capture a performance | Monitor and Plate show a local preview. Video Send shares a live stream. Recorder saves a take for rendering. Theia pictures require live capture. | Theia and Spout or From performance to MP4 |

### Family decisions

**Keep all 69 Video references separate.** No candidate passes the interface test at this snapshot.

- **Scenes + 8 and Scenes + 16** are the closest pair. [ScenesPads](../video/src/scenes.hpp) configures eight buttons with zero ports versus sixteen buttons with a polyphonic input and output. Only the latter can trigger and report local pads by channel. Scenes itself owns storage, learning and transition timing. Share a pad workflow and show a port comparison.
- **Blend and Blend+** share blend modes, checked in the preparer. Group routing and inserts change both wiring and operation. **Distance Field and Distance Field 3D** also differ in camera controls and surface outputs.
- **Mesh CV and Shader Cult CV** target different hosts. One controls clips, parts and morphs, the other supplies indexed shader parameters. **Text Cue** drives timed text. Keep docking and assignment instructions with each expander.
- **Split and Join**, **Video Send and Video Receive**, and **Video to Signal and Signal to Video** reverse signal direction. Pair their diagrams and retain separate jack tours.
- **Plate variants** share a visual design. Video adds a preview input and fullscreen interaction. Keep the Audio overview and Link plate destinations intact. **Vector Scope** draws traces from voltages despite its name. Route VEC users to Vector Render.

## Bridges to Audio

Use the [Drift manual source](../audio/docs/drift/manual.json) to distinguish Audio fragments from identically named Video fragments. Cross-link the relevant step in both directions. Keep one walkthrough for each shared task.

- **Launch music from a look.** Give Scenes and Drift the same clock, reset and grid. Patch Scenes SCENE out to Drift WT and assign WT to Scene. Compare a populated slot with an empty one, where only the picture changes. Reset after HOLD. Link the Scenes panel to Drift's scene controls. The [Scenes tutorial notes](scenes/TUTORIAL.md) are workshop material outside the current count.
- **Follow a score.** Start at Audio Drift `#score` and `#score-sync`. Route Score's current-section CV to Scenes SCENE in and match the section count in the menu. Check for the intended look at each boundary. This reverses who leads the performance. Keep the two wiring diagrams distinct.
- **Follow the same composition.** Pair the Audio and Video chapters for Blacker Vespers and Druckkammer. Pair Audio `#silence` with Video's fractal flight. Let Audio explain the arrangement and Video show the visual response. In Blacker Vespers, “Visual score” labels a Drift role. It does not imply a Score module dependency.
- **Cross the signal boundary.** Send sound to Vector Scope or Field Oscillator. For the reverse direction, scan a varying row with Video to Signal. A uniform row is silent. For a raster round trip, match sizes, connect SYNC directly and match the receiver range to CV or AUDIO. The blue-channel exercise tests this independently of musical pitch.
- **Capture sound with the image.** Link Media's audio outputs and Recorder's stereo inputs to the MP4 workflow. Distinguish take rendering from a live Spout capture before choosing the recording route.

## Pilot checks and evidence limits

1. **Known name.** Find Theia Bridge by display name and by Splice. Both should open the same panel at `#Splice`. Check that a numbered marker still selects the same control.
2. **Unknown name.** Start with “mix two groups independently”. The overview comparison should lead to Blend+ and its two-bus exercise without adding a fourth sidebar level.
3. **Reach a patch.** From Blend+ open Example patch and compare the two group outputs with the master. As a minimal control, use Pattern's example or Download first patch in Quick start. Check for moving rings and reverse Speed. Test the actual downloads with their listed dependencies in Rack from both online and offline manuals.

The 42 chapter records use the generic example button backed by [captured patches](../video/docs/captures/examples.json) and [volume patches](../video/docs/volume/). The 27 custom tours use separate hook content. Check each for a direct example or a linked host patch before assuming equal coverage. In particular, Scenes and its expanders describe actions in Rack. Give readers a route to a working host setup there. These are source findings and proposed acceptance checks. Browser navigation, downloads, playback and rendering remain untested in this audit.
