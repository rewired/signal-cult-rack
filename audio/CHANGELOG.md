# Changelog

## 2.3.1

### Audio fixes

- **Revenant** handles reverse grains at the end of the buffer and reduces the work needed for filtered sinc playback. IN L/R now line up with OUT L/R. Existing cables stay connected to the same ports.
- **Tension** keeps the high-frequency damping time consistent across sample rates. Above or below 48 kHz, the reverb tail may sound slightly different.
- **Cold Cathode** starts a cold discharge at the center of the wire when Character is zero. Randomize preserves the mesh and room lighting.
- **Hot Cathode** keeps circuit and monitor settings stable during randomization. Shared bias is available with cathode bias. Tube tables initialize when you first add the module.
- **rotor** improves reverse waveform interpolation. Two connected lights show an active **gearbox** link. Bypassing gearbox silences its outputs.

The Audio manuals include updated panel images and control descriptions. No patch conversion is required for patches saved in 2.3.0.

## 2.3.0

New modules include Tension, Revenant, Cold Cathode, Cathode Overdrive, Hot Cathode, rotor and gearbox.

Revenant tracks clock intervals in samples and aligns unmodulated divisions to the beat. Frozen long grains support extreme pitch ratios. The source feedback path follows the selected position, scatter and direction. In older patches with ROUTE below 100%, listen to the repeats and readjust POS, SCAT or ROUTE if needed. Dense patches now favor new starts over quiet older echoes. Manual descendants wait outside the active pool and may shorten to fit their parent. Linear remains the default. Cubic and filtered sinc are available in the context menu.

Tension processes three springs together at the host rate, including rates above 192 kHz. Full retains all stages. Eco shortens the early dispersion and changes the splash. Both modules save their quality choice in the patch. Existing parameter and port IDs are unchanged.

## Unreleased — Tape

The recorder and the three-head echo now have independent storage. Existing patches open with Live as the echo source. Choose Tape to echo recorded playback. Use Record echoes in the context menu to print the effect during recording. Feedback now acts during playback. Clocked heads follow the Spacing multiplier. Double-click Spacing with CLK connected and a note selected to restore 1×. Free heads can now exceed the recorder length. Home clears echo history and preserves the recording.

## 2.2.2

Drift now occupies 68 HP. Leave 18 HP more room in existing racks. The header is clear for dragging.
The six display tabs sit above the track rows. RUN accepts a gate, and each track has ROLL and MUTE inputs.
New instances use mono rows and four permanent eight-channel outputs for pitch, gate, Drift and velocity.
Existing output grouping settings still apply to the individual rows.

The optional Drift In Poly (8 HP, left) and Drift Out Poly (8 HP, right) each offer eight assignable buses.
Place them directly against Drift and check the matching edge lights. The complete setup uses 84 HP.
**Breaking change:** the individual EOS jacks are gone. Repatch EOS from Drift Out Poly and split out the
desired channel for a mono destination. Keep adjacent linked Drift modules together and put expanders on
the outside of the chain. Each expander addresses its immediate neighbour only.

## 2.2.1

Filter Cult adds models 72–81. Use the new Filter Control expander for A–D and model list selection. See the [combined changelog](../CHANGELOG.md) for TYPE, SHAPE and DETAIL cable migration. Stereo Orbit produces a stereo image from IN L alone. Spectral Gate delays its wet path by 512 samples.

## 2.2.0

[Combined changelog](../CHANGELOG.md) · [Audio manual](https://docs.signal-cult.works/audio/)

Drift keeps playing when a scene CV at WT returns to the active scene before a queued change takes effect. It withdraws the queued change instead of restarting the scene and discarding edits that have not been stored.

- **Drift** also fixes capture, linked timing and recovery after missing clock pulses. Reset clears track and arrangement state consistently. The reset and roll buttons still track presses when their CV inputs fire at the same time.
- **Score** preserves gesture articulation, recovers older OMN imports and corrects Studio edits, capture, transport and polyphonic playback. The secondary socket range now resolves to the correct block positions.
- **Filter Cult** reuses coefficients across matching voices while preserving independent filter state. Gate handling and analyzer updates are more reliable.

## 2.1.4

Score follows chords or root notes from a keyboard while written phrases supply rhythm, dynamics and articulation. New operations combine separate rhythm and pitch phrases, vary them repeatably and switch material by section. The Studio includes eight examples and shows the notes that actually sounded. New sockets add clock input and output, a position ramp input, an end of phrase trigger, phrase and arrangement ramps and a polyphonic CV input. Receiving Scores now take over the tempo of their source. Existing cables stay connected. Existing Score projects still open. Projects saved in this version cannot be opened in earlier versions.

The manual covers Score in six chapters with audio clips, four Rack patches and a language reference. It uses zoomable SVG panels in both themes. Panel lettering uses embedded Rack and Signal Cult fonts.

## 2.1.3

Drift and FilterCult now use shared controls for the base value and CV influence.

## 2.1.2

Drift now shows the full seed number in the tooltip. When the panel shows a queued seed with a leading `>`, the tooltip lists both the active seed and the next seed. The timing of seed changes is unchanged.

## 2.1.0 · VCV Library candidate

The Rack manifest, package and manual now share one version. Routine updates increment the final number, starting with 2.1.1 and 2.1.2. A larger version change requires an explicit milestone. Existing module IDs and patch connections stay unchanged.

The credits document the Filter Cult models and clarify permission to share complete official example packages free of charge.

## v0.0.14

The visual manual keeps the selected port or parameter description directly below the control list on desktop and below the panel on phones. Drift now has a separate ROLL explanation and unobstructed panel captures. Existing patches need no migration.

## v0.0.13

Drift, Filter Cult and Plate now use the shared Signal Cult branding. The manual shows fresh Rack captures for every panel and all six Drift pages in both themes. Existing patches need no migration.

## v0.0.12 · Plate

Label instrument rows with the new 4 HP Plate. Double-click to name a row. Right-click to select its modules, change the accent or jump to another Audio or Video Plate. Existing patches need no migration.

## v0.0.11 · Plugin author

The Rack manifest now lists Signal Cult as the author. Module IDs, controls and patch compatibility are unchanged from v0.0.10.

## v0.0.10 · Windows build and verification

Drift now uses explicit names for track parameter IDs, note events and repeat counts. Formatting is consistent across the sequencer. The Windows build checks the plugin, compiles the Drift regression suite and runs Filter Cult model tests. Both manuals link back to the Signal Cult project index.

No module IDs, controls or patch wiring changed from the previous release. Patches from before Audio 0.0.9 or Video 0.9.1 still require the migration below.

## v0.0.9 · Plugin ID migration

**Breaking change.** Signal Cult Audio now uses `SignalCultAudio` (formerly `DriftLab`) and Signal Cult Video uses `SignalCultVideo` (formerly `SignalCult`). Module IDs, wiring and parameter numbers stay the same. A patch with the old IDs needs the old plugins until converted.

1. Back up your patches and module presets. Install the new builds of both plugins if your patch uses both.
2. Extract the Patches ZIP and open **Signal Cult Migration.html** locally. Select one or more original .vcv or .vcvm files and save each converted copy. Keep external media next to the patch as before.
3. Open the copy in Rack and check the modules and wiring before saving. For presets, use the new module's Load preset command. Keep the old builds until you have checked all copies. Do not save an original with missing modules.

## 0.0.8 · 2026-12-18

Rack manifest version 2.0.0.8. The plugin, module, port and parameter IDs are unchanged.

- Move FILL IN to the left input bank. Arrange the top buttons as RUN, RST, HOLD, FILL and ALL. ROLL now sits next to SEED on the selected track.
- Add a shared manual home page, keep old Drift links working and refresh both panel themes, clickable controls and example screenshots.
- Include Inklen Cable Colour Key and consistent signal colors in all 13 example patches and the Melody Lab template.
- All public examples and Melody Lab exports open stopped with no audio device selected. Install MindMeld PatchMaster and stoermelder PackOne (GLUE and GOTO), choose an output in Audio 2 and press Shift+1 to find RUN and RST. One press of RUN starts both sequencers in dual-Drift patches.
- The Patches ZIP includes Drift.html, FilterCult.html and the Inklen preset signal cult.vcvm. Extract the archive before opening either manual.

- Restore visible PackOne labels in Rack, including downloads from the Drift manual and Melody Lab. The patch controls and sound are unchanged.

## 0.0.7 · 2026-12-18

Rack manifest version 2.0.0.7. Drift stays at 50 HP. Parameter IDs through 609 retain their previous meaning.

- Add Filter Cult, a 30 HP polyphonic stereo filter with 71 models, two example patches and a separate online manual. The plugin keeps the `DriftLab` ID so existing patches still load. The module IDs are `Drift` and `FilterCult`.
- Choose a starting point with grouped undo or apply an Ensemble role to generated steps. Pinned notes and rests keep priority.
- Play 16 arpeggio patterns over the scale, FORM or polyphonic CHRD. Set the number of octaves and the first pattern position.
- Use Breath, four-bar Memory, Conversation, Borrow and Journey per track. Drive Journey from FORM or the existing WT input in Energy mode.
- Capture suggests two-bar windows based on repeated notes, rhythmic changes and root endings. Audition them before writing steps.
- The Architecture of Silence pairs a sustained sine sub with a lightly driven upper octave and 75 ms pitch slides.
- The manual adds an interactive arpeggiator and three full arrangements with patch downloads, stereo FLAC recordings and section markers.

## 0.0.6 · 2026-12-17

Rack manifest version 2.0.0.6.

- Added a last-visit explanation in EDIT, two-bar Keep Take comparison with undo, phrase endings via Land on and track interaction via Leave Space. The EDIT exercise demonstrates the pitch and rhythm changes.
- Added GROOVE + FILLS to PLAY. Borrow timing, velocity and gate length independently and trigger temporary fills.
- Added contour, gravity, tension, extended chord roles, motif transformations, track relationships and evolving variations. Seeds now reach 999999 with an optional wider CV range.
- Added a rolling 64-bar capture buffer, arrangement controls, shared modulation targets and transport and scene links between adjacent Drifts.
- Added Velvet Relay with a Rack patch, an interactive FLAC exercise and six lessons. The source checkout includes an experimental MIDI conversion tool.
- Added seeded ratchet ranges, even or changing hit spacing, legato and pitch glide in FEEL → PHRASING. The EDIT listening exercise now groups controls and folds away explanations.
- Added per-step accents, ghost notes and adjustable flam spacing in FEEL → ARTICULATION. The manual includes a listening exercise and a velocity patch.
- Added FIRST, LAST, FILL, PREV and EVERY 2–16 under FEEL, a momentary FILL button and a FILL IN gate jack. Existing input and parameter IDs are unchanged.
- EDIT now offers per-step probability, gate length and early or late microtiming via FEEL.
- Added CHRD for up to 16 incoming pitches. FORM can follow the bass, individual voices or the nearest chord tone.
- Choose Note, Beat or Bar under Chord input timing. The Mercy Circuit tutorial includes a listening comparison.
- Expanded Drift to 50 HP and grouped inputs on the left. Existing port IDs are unchanged. Allow four extra HP in older patches.
- Added Mercy Circuit, a 105 BPM Atomic arrangement with an interactive tutorial and stereo FLAC.
- Expanded jack descriptions and added listening comparisons for Weight and Humanize.

## [0.0.5](https://github.com/rewired/signal-cult-audio-vcv/releases/tag/v0.0.5) · 2026-12-17

First public Signal Cult Audio release. Windows x64, Rack Free 2.6.6. Manifest version 2.0.0.5.

- Drift sequences eight tracks with up to 64 steps each. Edit individual notes, shape rhythms, store scenes and combine chord roles and motif replies in FORM.
- The interactive manual includes a melody lab, four starter patches, two full arrangements and stereo FLAC recordings.
- Added Rack manual URLs, bounded parameter reads and reset handling for transport, trigger and seed CV state.
- Preserved the DriftLab plugin slug, Drift model slug and existing port and parameter numbers. Earlier patches retain their wiring.
