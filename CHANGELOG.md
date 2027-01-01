# Signal Cult for VCV Rack · Changelog

[Manuals and downloads](https://docs.signal-cult.works/) · [Published releases](https://github.com/rewired/signal-cult-rack/releases) · [2.2.0 guide](docs/2.2.0.md)

## 2.4.0

### Breaking change for local test builds

The module ID for Analog Scope changed from `AnalogScope` to `AS-01`.
Use the updated Petal Voice example. For other patches, keep a backup and
record the settings and connections in the previous build. Add AS-01 to
a copy of the patch, restore its controls and reconnect the cables.

### Maintenance

- Preserve XY voltages on native VEC cables while reusing repeated curves. Scan builds its harmonic tables without a panel and includes the highest band at low pitch.
- Keep stereo effects normalized from left to right in bypass. Slew Clip uses the 48 kHz pole response at other rates. DV voices retain their noise clock above 48 kHz and follow rate changes during a hit.
- Keep the color editor selection within the refreshed text. SDF to VEC requests a connection before reporting contour counts. AS-01 spans successive frames within its retained history.

### Audio

- Build a stereo effects chain with Pole Mix 15, Opto Dyn, Slew Clip and HP LP Matrix. Shape slides and accents with Tieglide CV, play Tieglide Bass and extract pitch, level and triggers with Pitch Trace.
- Search for DV Kick, DV Snare and DV Hats. Each voice samples its model and dynamics on a trigger. Nine Lives changes all nine sounds over four bars using Drift.
- All published 2.3.3 IDs remain in place. If you used development builds, back up your patches and recreate the affected modules using their original settings and connections. The development names Morph, Afterglow, Corrosion, Feral, Articulation, Venom and Extract now use PoleMix15, OptoDyn, SlewClip, HPLPMatrix, TieglideCV, TieglideBass and PitchTrace respectively. Kick, Snare and Hats now use DVKick, DVSnare and DVHats. Port and parameter indices are unchanged. There are no aliases.

### Video

- Turn distance fields into contours with SDF to VEC, animate their points with Vector Motion, play them with Scan and inspect signals on AS-01.
- Process image, mask, individual colour channels, distance and vector signals through Rack modules. Analog scans can lose detail. Use Split and Join to treat RGBA channels independently.
- Format Master can mark native cables with digital spiral styling. Existing saved preferences are preserved. Shape previews follow modulation, live previews remain visible in low room light and the external monitor waits for the first frame.

## 2.3.3

### ⚠️ Breaking change — Rift is now Strange Pact

**Back up your patches and presets before updating.** The module ID changed from `Rift` to `StrangePact`. Rack cannot automatically restore the old module or its cables. There is no automatic conversion.

1. Before upgrading, open each affected patch in [Signal Cult 2.3.2](https://github.com/rewired/signal-cult-rack/releases/tag/v2.3.2). Save a copy and record the Rift settings and cable connections.
2. In 2.3.3, open the copy, add **Strange Pact**, restore the settings and reconnect the cables. Recreate any Rift presets you use.
3. Check the result and save under a new name. Keep the original file for use with 2.3.2.

The bundled examples and manuals now use Strange Pact.

### Panels and playback

- Panel footers now clear the screws consistently. The accent stripes on Plate 2P, 4P and 8P stay softly lit when you dim the rack.
- Score handles reversed phrases more reliably. Tape handles scanner boundaries at high sample rates, and Particles guards against invalid signal values.
- Disconnecting a gate resets its state. More CV settings and digital video cable changes support Undo and Redo.
- Shader Rite keeps the initial CV values during offline export. Video fixes also cover overlapping subtitles, recording errors and graphics resource cleanup.

### System requirements

Signal Cult requires macOS 11 or later on Mac. For video clip playback and export, [install FFmpeg and ffprobe](https://docs.signal-cult.works/video/#ffmpeg) and restart Rack.

## 2.3.2

### Video fixes

- **Blend+** now records blend mode changes in Rack's undo history. Use Ctrl+Z (Cmd+Z on macOS) to restore the previous mode. Selecting the current mode again preserves the redo history. This also applies to other Video menus that use the same control. [Issue #3](https://github.com/rewired/signal-cult-rack/issues/3)

## 2.3.1

### Audio fixes

- **Revenant** handles reverse grains at the end of the buffer and reduces the work needed for filtered sinc playback. IN L/R now line up with OUT L/R. Existing cables stay connected to the same ports.
- **Tension** keeps the high-frequency damping time consistent across sample rates. Above or below 48 kHz, the reverb tail may sound slightly different.
- **Cold Cathode** starts a cold discharge at the center of the wire when Character is zero. Randomize preserves the mesh and room lighting.
- **Hot Cathode** keeps circuit and monitor settings stable during randomization. Shared bias is available with cathode bias. Tube tables initialize when you first add the module.
- **rotor** improves reverse waveform interpolation. Two connected lights show an active **gearbox** link. Bypassing gearbox silences its outputs.

The Audio manuals include updated panel images and control descriptions. No patch conversion is required for patches saved in 2.3.0.

## 2.3.0

### Audio

Signal Cult now has 100 modules. Explore seven new additions with 14 new patches in the Audio ZIP.

- **Tension** sends stereo audio through three springs. Shape the initial drip and the decay independently.
- **Revenant** feeds grains through eight generations with clock sync, freeze and an external insert.
- **Cold Cathode** turns gas discharge into distortion, optical CV and ignition pulses. Its **Cathode Overdrive** expander exposes ten digit gates and the decimal point.
- **Hot Cathode** offers seven stereo tube models, from the 6P1 and ECC83 to the 300B.
- **rotor** models six electric motors. Use **gearbox** to scale the shaft motion, drive quadrature modulation and send eight live values to Shader Rite.

Start with Still Current for motor synthesis or Night Drive VIS for live visuals. For Iron Return, load the included Iron Return.wav in NYSTHI Simpliciter after extraction. See the Audio ZIP guides for dependencies and shortcuts.

### Video

- Shader Rite and each Shader Rite CV bank accept eight channels on the first CV input. Patch an individual row to override that channel.

- IMAGE, MASK and CHANNEL outputs now send a grayscale scan alongside native video. Use a scope, filter or wavefolder on the voltage branch, or patch an oscillator into a video input. See **Analog video over Rack cables** in the Video manual.
- Recorder saves the voltages where an external processor feeds the video graph, together with the starting scan phase.
- **Beta compatibility** — Older takes containing Luma Drive may replay automation on the wrong controls. Render those takes with the build that recorded them, or record new takes with this build. Keep the original files.

## 2.2.3

### Audio

- Overchoir is a 16-voice stereo oscillator with two spectral snapshots per voice. Strange Pact couples two chaotic oscillators through shared XY memory.
- AMP and CONE model an amplifier and a loudspeaker. Dock them to feed the speaker load back into the amplifier.
- Tape records stereo loops with overdub and reverse playback. Its three echo heads can follow different clock divisions.
- The Particles suite connects image scanning in Imprint to a stereo microsound voice (Dust), a multi-head delay (Decay) and synchronized sound and image glitches (Corrupt).
- Filter Rite previews each of its 81 models on the incoming signal. Drift and Score now start empty and stopped. All eight Drift tracks initialize at the same rate.

Score resumes when a high FRZ cable is removed. The Score exercise now explains EXT WAIT, EXT SYNC, the measured tempo and EXT HOLD.

### Video

- Pitch Halo displays up to 16 pitch and gate pairs as an image or vector scene. It retains the development model ID Ascend.
- Shader Rite Audio supplies stereo levels, spectrum and history to shaders. Select the Telemetry preset to see the analysis.

- New Recorder takes preserve the starting Text Cue and manual line changes alongside trigger cables. Older takes cannot recover unrecorded button presses.
- Text Cue reports silence correctly on ACTV and shows the effective OFFSET. Undo restores the Reload file for this session. Trigger preview, bypass indicators and Text rendering now follow the current cue when switching expanders.
- Scenes skips locked controls on Broken FM, Raster Rupture, Grid Rot, Bucket Rot and CRT SIM. Locking a knob mid-fade stops its movement. Unlock and recall again to resume scene control.
- On clock timeout or unplug, Scenes applies a queued change once. The first returning pulse begins a new bar.

### Link

Receive routing menus safely ignore actions after the target module has been removed.

Source checks now include all 18 Score patches and check cable endpoints, GLUE labels and GOTO destinations. No patch migration is required.

## 2.2.2

### Drift and polyphonic expanders

Drift now occupies 68 HP. Leave 18 HP more room in existing racks. The header is clear for dragging.
The six display tabs sit above the track rows. RUN accepts a gate, and each track has ROLL and MUTE inputs.
New instances use mono rows and four permanent eight-channel outputs for pitch, gate, Drift and velocity.
Existing output grouping settings still apply to the individual rows.

The optional Drift In Poly (8 HP, left) and Drift Out Poly (8 HP, right) each offer eight assignable buses.
Place them directly against Drift and check the matching edge lights. The complete setup uses 84 HP.
**Breaking change:** the individual EOS jacks are gone. Repatch EOS from Drift Out Poly and split out the
desired channel for a mono destination. Keep adjacent linked Drift modules together and put expanders on
the outside of the chain. Each expander addresses its immediate neighbour only.

### Video modulation

Right-click a direct CV control and open **Signal Cult Video default range** to choose 0–10 V or ±5 V for new modules. Existing modules keep their settings. Older patches without saved ranges still open at 0–10 V.

### Linux builds

The media header fallback now uses ar, zstd and tar. Linux builds can verify the OpenSSL source archive with sha256sum. Neither step requires Debian package tools.

## 2.2.1

### Patch compatibility

- Signal to Video and Video to Signal are now Luma Drive (`SignalToVideo` → `LumaDrive`) and Luma Probe (`VideoToSignal` → `LumaProbe`). Replace these modules and reconnect their cables when moving a patch to 2.2.1.

- Filter Cult and Filter Control are now **Filter Rite** (`FilterCult` → `FilterRite`) and **Filter Rite CV** (`FilterControl` → `FilterRiteCV`). Shader Cult and Shader Cult CV are now **Shader Rite** (`ShaderCult` → `ShaderRite`) and **Shader Rite CV** (`ShaderCultCV` → `ShaderRiteCV`).
- Before upgrading, save your patches, shader sources and model lists. Rack cannot load modules with the previous IDs. Rebuild them using the new models and reconnect the same ports. Place Filter Rite CV on the left of Filter Rite and Shader Rite CV on the right of Shader Rite.

- Video to Signal is now **Luma Probe** (model ID `VideoToSignal` → `LumaProbe`). Signal to Video is now **Luma Drive** (`SignalToVideo` → `LumaDrive`).
- Before upgrading, save a copy of any patch using these modules and note the settings and cables. Rack cannot load the old IDs with 2.2.1. Insert the corresponding new modules, restore the settings and reconnect the same ports. Save the rebuilt patch under a new name. The Raster Loop example already uses the new IDs.

### Score and Drift

- Choose a meter and group accents in both modules, including 5/8 as 2+3 or 3+2. Score sections and Drift FORM parts can change meter. Individual OMN phrases and Drift tracks can repeat independently. External clock pulses still count quarters at 1 PPQN.
- Try Five and Seven and Three against Five in the Score and Drift manuals. Capture and take recall in Drift use the actual bar lengths, up to 64 steps per destination.
- Score Studio checks code drafts as you type. Jump to errors, save incomplete drafts and keep the last applied program playing. The Arp editor shares Drift's 16 modes and converts a preview to editable pattern code.
- Score now highlights Macro expressions and leaves disconnected expander lights off. The expanded manual starts with the Three Lines workshop.

### Filter Rite and Linux builds

- Fixed Filter Rite transitions and freeze, Drift timing and capture, and meter propagation in Score. Mixed-direction text now handles repeated number separators consistently.

- Filter Rite now offers 81 models on a 30 HP panel. Use the magnifying glass to search by name or tag. Build lists of up to 64 steps in the Step editor and set a transition for each exit. The books button switches between the list and the standalone model.
- The optional 8 HP Filter Rite CV sits immediately to the left. Patch CV for equal-width step selection across 0–10 V, or leave CV open and use STEP and RST. A–D control model-specific parameters with independent Influence.
- Patch migration: remove old TYPE, SHAPE and DETAIL cables before upgrading. Reconnect SHAPE and DETAIL modulation to A and B on Filter Rite CV. Replace TYPE sweeps with a model list and connect the source to CV. Check the step order and modulation depths before playback.
- Linux builds now check EGL, GBM and PipeWire headers with the target compiler and fetch verified headers when needed.

### Score adds two expanders, independent inputs and portable programs

- **Play three instruments at once.** The 40 HP score reads Poly 1. Place score in (10 HP) directly on its left for Poly 2 and 3, eight more CV inputs and eight gates. SOURCE changes only the stream called `in`. Direct `(poly-in 1)`, `(poly-in 2)` and `(poly-in 3)` stay connected to their physical inputs.
- **Route eight polyphonic parts.** Monitor A–H on the main panel. Place score out (12 HP) directly on the right for E–H and CV and TRIG 5–12. The lower LEDs indicate an active link.
- **Open and save .score files.** Use **Open Score** or **Save Score As** in Studio or the module menu. Apply or revert pending edits first. The UTF-8 file contains the program. Save your Rack patch separately for wiring, controls and recorded gestures.
- **Try the new routing.** Start with [Three Inputs.score](docs/score/Three%20Inputs.score) or the six updated Rack examples. The dedicated Score manual covers Studio, the language and both expanders.

#### Breaking change for existing patches

Back up your patches and allow room for the wider panel. Replace numeric poly destinations 1 through 8 with A through H. Move former expander inputs 1 and 2 to 2 and 3. Check unversioned text files by hand.

Replace cv, cv-b, cv-c and cv-d with `(cv-in jack channel)` using jack 1, 2, 3 or 4 respectively. For ext-cv address n, use jack 5 + ((n − 1) modulo 8) and channel 1 + floor((n − 1) / 8). For example, ext-cv 9 becomes `(cv-in 5 2)`.

## 2.2.0

Changes since [2.1.4](https://github.com/rewired/signal-cult-rack/releases/tag/v2.1.4) for the combined `SignalCult` plugin. Three new Video modules bring the total to 77. Patchport has a separate release cycle.

### Video

- **Scenes** stores eight snapshots of video controls. Recall a cut or fade immediately, on the beat or at the next bar. Hover over a pad to preview changes. Connect Drift to drive changes in either direction.
- **Scenes + 8** and **Scenes + 16** expand the bank to 40 pads. The [three guided patches](docs/scenes/TUTORIAL.md) demonstrate both directions of control and a Blend+ crossfade.
- **SVG** can morph between keyframes under CV control. The patch can store the SVG frames for recall.
- Fixed stale video frames, stacked cable removal, transport triggers, take automation and rendering history after jumps. Improved Mesh, Mesh CV, Shader Cult and Text Cue handling. See the [Video changelog](video/CHANGELOG.md) for details.

### Audio

- **Drift** cancels a pending scene change when CV returns to the current scene. This preserves playback and unsaved edits. Fixed capture, reset and timing after clock gaps.
- **Score** preserves gesture articulation and recovers older OMN imports. Fixed editing, polyphonic playback, transport and socket handling.
- **Filter Cult** keeps channel state independent when voices share filter coefficients. Fixed gate handling and analyzer updates. See the [Audio changelog](audio/CHANGELOG.md).

### Link and Internet sessions

- The optional [Link desktop bridge](link/internet/README.md) connects two Rack sessions over WebRTC with a signaling service and optional TURN relay. Direct TCP is also available. Run the bridge separately on both computers. Private LAN sessions still work with Rack alone.
- The bridge carries control signals. Audio, video and Ableton Link clock sync stay local. The [signaling service](link/internet/ops/OPERATIONS.md) supports key revocation, per-IP limits and monitoring.
- Fixed LAN16 event delivery and session cleanup. Bypassing SEND now releases gates and clears its signals. Bypassing RECEIVE discards queued hits. Unused sources free up slots.
- Fixed saving and reloading settings in Windows profiles with non-ASCII names. macOS uses the current Keychain API with the existing service and account identifiers.

### Panels, manuals and builds

- Aligned panel titles, selectors and action buttons. CV bank changes support undo. Video ports use signal colors and steady plug LEDs.
- Updated visual manuals, help navigation, interactive examples and Score lessons. The 3D tour has updated panels, surface textures and display covers.
- Added stricter compiler checks, package license checks, module regression tests and a Windows LAN16 transport watchdog. The optional desktop bridge has its own builds for Windows x64, Linux x64 and both Mac architectures.

### Before opening existing patches

- **Link now clips CV and V/OCT to ±10 V per voice.** Check patches that send wider ranges, including connections to older versions. Scale signals before SEND if needed.
- Earlier builds lack the three Scenes modules. Keep a copy of the original patch before saving with these modules. Use matching builds and [LAN16 examples](link/README.md) on both computers.
- The plugin ID remains `SignalCult`. For projects from earlier standalone betas, follow the [beta compatibility notes](README.md#opening-patches-from-earlier-betas).
