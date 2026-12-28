# Panel control catalogue and review

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

This standard applies to Audio, Video, Link and Patchport, including first uses, new modules, expanders and custom controls drawn inside displays. Start with the interaction, then select an existing control. Do not design a new control family inside a module.

For new and revised panels, check that inputs stack vertically on the left and outputs stack vertically on the right, with the main output at the bottom right when present. Check [reversible CV banks](PLUGIN-ARCHITECTURE.md#reversible-cv-input-banks) in both orientations. Before placing controls, review [patching ergonomics and jack alignment](PLUGIN-ARCHITECTURE.md#patching-ergonomics-and-jack-alignment), including how to group paired rows with alternating labels.

Check [panel titles and clear drag areas](PLUGIN-ARCHITECTURE.md#panel-titles-and-clear-drag-areas) at 100% in Light and Dark. Keep module titles and suffixes neutral and lowercase, except for the uppercase format label `POLY` on Drift In and Drift Out. With Rack module positions unlocked, drag from the signet, title and both ends of the title bar. Verify that the module moves without activating a control. Check that the only UI in the footer is the passive connection LEDs and their line, with no mouse targets.

## Expander connection lights

Use Score and Drift as the reference for adjacent I/O expanders. Arrange **IN expander â†’ host â†’ OUT expander**. Keep the family name and a neutral `in` or `out` suffix in the shared header. Preserve the separate uppercase format label `POLY` on `drift in` and `drift out`. Continue the host's header and footer across the group. Use the contrasting output surface on OUT expanders.

Use [`sc::ui::addDockLight`](../cpp/include/sc/dock_light.hpp) on both sides of each supported seam. The host has a light on each supported edge. The IN expander has its light on the right, the OUT expander on the left. Each passive LED sits 10 px from the shared edge at Y 359, with a 5 px bezel radius and a 3.3 px lens radius. Keep this space clear of labels and screws.

A live link lights both lenses in the shared Audio accent and draws a 2 px line from each center to the seam. The two halves form one continuous line, so the state is readable without color. Drive each side from its actual link flag. With a missing or incompatible neighbor or either module bypassed, show dark lenses and no line. The lights have no hit area or gesture. Place interactive chain handles in the panel body, outside the footer and title bar.

Check both seams independently at 100% in Light and Dark. Connect each expander, bypass and restore either end, then disconnect it. Check that the line meets across the seam and the other link stays independent. Show the real connection state in manual captures.

## Choose a control

| User intent | Shared contract | Reference |
| --- | --- | --- |
| Open, reload, edit or navigate | `sc::ui::PanelActionButton`, Material Symbols Sharp and a tooltip | SVG, Text Cue |
| Choose a technical value | E, recessed value and product-accented `expand_more` | Format Master |
| Select a resource or named property | C + E, same field with a leading symbol | Mesh, SVG, Shader Rite |
| Change a persistent mode | Named toggle with a readable state, no disclosure arrow | Shader Rite BUF A |
| Display a name, path or error | Passive readout, explicit actions in the resource menu | Mesh |
| Trigger a gate or change a hold state | Round Rack hardware button, momentary or latching according to function | `VCVButton`, `VCVLatch` |
| Operate transport or a mixer | Round transport or compact channel controls, preserve the fader path and cable clearance | Score, Blend+ |
| Adjust a modulated value | `addCvKnobPair` or `DynamicCvKnob`, reversible banks where applicable | SVG, Patchport |
| Play or recall a pad | Existing Scenes family is the reference. Reuse its interaction contract and extract a shared pad renderer before adding a new consumer. | Scenes, Scenes+, Scenes+16 |

Use [the architecture guide](PLUGIN-ARCHITECTURE.md) for sizing, palettes, component APIs and the icon mapping. Existing special-purpose implementations are migration references only. Do not clone them.

## Signal buttons and performance pads

For HOLD, GATE and similar signal controls, prefer Rack's round hardware buttons with a recessed rim, raised cap, visible press travel and a short adjacent label. Use `VCVButton` for a momentary gate that releases on mouse-up and `VCVLatch` for a hold that persists until the next press. Choose by behavior, preserve existing parameter semantics and show persistent state with a visible cue such as a depressed cap or an ON label. Score uses a latch for RUN and momentary buttons for RST and KEEP. Drift's custom `KeyButton` is a migration reference only.

For performance and recall pads, follow [Scenes](../../../video/src/scenes_panel.hpp), Scenes+ and Scenes+16. Use a rounded rectangular rubber face, a readable number or label, visible depression on press and an illuminated active face. The reference pad measures 63 Ã— 56 Rack px. Keep empty and populated pads distinct. Where supported, pulse the border for queued recall (blue) or armed storage (red) and identify the mode with text or a symbol. Keep the press separate from the recalled state. Extract the shared renderer before introducing another consumer.

## Make internal processes visible

Review every new or revised panel from the player's perspective. Pay particular attention to panels with only jacks, knobs and labels. With the manual closed, follow a representative signal through the module and change one control at a time.

1. What happens to the input signal, or what does the module generate?
2. How do the parameters affect that process?
3. What is the current result?

If an answer is hard to infer, choose the simplest visual that makes it clear. A schematic is worthwhile when it helps the player understand the process, make an adjustment or find a problem. Skip the extra display when the existing panel already answers these questions.

| Module type | What to show |
| --- | --- |
| Filter | Frequency response with the cutoff and resonance peak |
| Waveshaper | Transfer curve relating input level to output level |
| Delay | Echo spacing and how successive repeats decay with feedback |
| Compressor | Compression curve and current gain reduction |
| Physical model | How parts move or interact, as in Cone and String Rite |
| Spectral processor | How energy is distributed across frequencies, as in Overchoir |
| Sequencer | How events unfold over time and which step is playing, as in Drift |
| Video effect | How the effect transforms an image, for example by showing a grid before and after a warp |

## Schematic displays

Use a schematic when seeing the relationship between a control and its result helps the player make a decision. Keep the reference geometry still and let the part affected by the signal move or change emphasis. Use a dark display surface in both themes, fine neutral guides, a clear accent for the current state and nearby labels with units for precise readings. Keep the diagram intelligible when motion stops. Identify schematic or exaggerated motion in the manual.

| Reference | What the player sees | What to carry forward |
| --- | --- | --- |
| Cone prototype | A loudspeaker cross-section locates the cone and voice coil within the frame. Frequency in Hz, travel in mm with a trace, and coil temperature change in °C share the display. | Put the mechanism, its motion over time and the measured quantities together. Use the prototype as a display reference only. The panel title remains lowercase. |
| Tape | Two reels follow transport speed and direction. The status strip gives the transport state, signed speed and loop length. Three head markers occupy distinct heights on the stereo timeline. | Use motion for direction, text for exact state and position for head identity. A stopped tape must still show where the heads are. |
| Overchoir | The partial spectrum sits above a four-second spectral history. The scan line shows where the engine reads the history. SCAN moves the line and SHEAR changes its slope across frequencies. | Give an abstract process a readable spatial model. Keep the read position visible over the stored material and show the corresponding values beside it. |
| String Rite | Six labeled strings line up with their playing controls. The Strings view shows motion relative to the bridge and pickups. Attack shows how a pick, finger pad or nail meets the selected string, with a common gold contact marker. | Keep one position per voice. For comparisons, hold the contact reference steady so changes in shape and width are easy to see. |

At 100% in Light and Dark, change one relevant parameter at a time. Check that the corresponding feature changes, the reference stays legible and the readout agrees with the state shown. Check idle, active and held or stopped states where applicable.

## Sequencer displays

Use [Drift's lane overview](../../../audio/src/drift/panel.hpp) as the reference for a multi-track sequencer. The overview should answer three questions at a glance. Which track is selected? Where is each track playing? Which tracks are sounding?

- **One row per track.** Drift keeps eight numbered lanes in a stable order. Track identity stays on the left, the sequence occupies the middle and M, S and the gate indicator stay on the right.
- **Time runs left to right.** Each lane fits its own 1–64 steps into the available width. Read horizontal position as progress through that pattern. Different lengths need independent playheads.
- **Pitch runs bottom to top.** Short marks trace the pitch contour. Rests sit on the baseline. Keep an empty lane clear so it cannot be mistaken for a repeated low note.
- **Selection and playback are independent.** A tinted row with a solid leading bar identifies the selected track. A vertical highlight and bright step mark identify the current step within each lane. Keep the contour visible through the highlight.
- **Keep the arrangement visible.** Dim muted, sleeping and solo-excluded lanes in place. Keep mute and solo legible by letter. Separate the pending-change dot near the track number from the gate light at the far right.
- **Separate overview and editing.** In Drift, click a lane to select it and click the selected lane again to open its editor. M and S have independent targets. Switching focus must leave playback undisturbed.

Check a stopped pattern, an empty track, a track with rests and simultaneous short and long loops. While playing, select a different row, mute and solo tracks and open the editor. Verify that focus, playhead and gate remain distinguishable in both themes at 100%.

## Native encoder sizes

Choose a native size with `sc::ui::encoderGeometry` for the intended role. Keep the 30 px default for existing compact banks. The 36, 42, 54 and 78 px controls have independent cap, track and hit radii. For example, four auxiliary controls next to a 54 px Resonance control use the same 54 px geometry. Never enlarge a 36 px control to fill the slot. Keep bevels, pointer widths, marks and ring strokes optically consistent. Scaling the whole Rack viewport or a complete capture for display is fine.

Drag the cap for Base and the surrounding zone for signed Influence. Capture the selected zone until release. Shift adjusts finely. Double-click resets only that zone. Keep inaccessible controls disabled and show names, numeric values and signed amounts in the editor. Verify both drag zones, a negative modulation depth, neutral and patched states and clipping at both endpoints at 100% in Light and Dark. In manual overlays and 3D views use the same centers, native sizes and 270Â° travel. Scale the camera or the complete assembly for framing.

The paired module layout uses existing PanelActionButton controls for search, step editing and list enable. Its browser uses a modal selection surface with the same encoder renderer, keyboard search, highlighted results, arrow navigation and Escape to leave without applying the draft. List and model management actions belong in context menus. Step values are dynamic targets. Keep the selected step stable throughout a drag.

## Signature parameter locks

On a lockable 30 px CV knob, Shift + right-click toggles the lock. The context menu offers the same action. Keep the accent ring and label, and draw a dark padlock on a white circular badge at (22, 8), radius 7.4 px, in both themes. The badge is part of the knob and has no separate hit area. Keep the lock readable without relying on color. Test the menu, undo, redo, saved state and a Scenes recall with the knob locked.

## Before introducing a control

1. Search this catalogue, the kit headers and existing consumers by function. Record the chosen component and why its existing states suffice. A new combination of existing controls does not need a new class.
2. If a capability is missing, define it in this catalogue and implement or extend the reusable part in `shared/kit/cpp/include/sc/` before wiring the first consumer. Put drawing, dimensions, hit geometry, feedback and common event behaviour there. Keep parameter bindings, DSP and domain data local. Use callbacks or adapters for local behaviour.
3. For a new family, show a side-by-side Light and Dark sample at 100% in context before rolling it out. Include the narrowest size, long labels, hover, pressed, disabled, selected and error states where applicable. Align glyphs, text and disclosure arrows vertically. Keep identical bounds across themes and protect adjacent controls from accidental clicks.
4. For pads, explicitly define momentary, latched or queued behaviour. Distinguish empty, populated, active, armed, queued and unavailable states where applicable. Document mouse press, release outside the pad, drag, modifier, CV or gate and reset behaviour. Keep destructive operations out of the primary performance gesture.
5. Verify in Rack with and without cables. Check parameter IDs, automation, save/reload and undo where applicable. Update captures, markers and offline manuals. Ship the shared definition, test and consumer together.

## Review and enforcement

Run `python assemble.py check` at the repository root. It checks common local C++ widget declarations against [the existing inventory](existing-controls.txt). Remove entries when migrating old code. Never add an inventory entry solely to make the check pass. A genuine domain-specific surface needs a documented reason and review of its reusable parts. The check is intentionally limited to source patterns. Review hand-drawn regions, embedded editors, template aliases and changes to existing widgets manually.

## Rhythm editor

Use \`sc::rhythmEditor\` from Studio or a track action. The 936 Ã— 596 modal
scales uniformly. It uses shared panel buttons in both themes and four rows
of 16 numbered 52 Ã— 51 cells. Click to cycle normal x, accent X, soft o and
rest -. Click a dim cell or use âˆ’/+ to set 1â€“64 steps. Follow Length uses
the source count. Follow Meter toggles vertical guides. Gold indicates a
bar and white a group. The underline and step number show playback.
Fit to Bar divides a bar equally. Rotate wraps and Duplicate caps at 64.
Clear resets the cells. HITS and Euclidean Fill replace the active mask.
Copy and Paste transfer a fixed grid via the text clipboard. Beat and Swing
Grid are global. Apply or Enter commits one undoable edit. Cancel or Escape
discards it. Off restores source timing. Preserve letter states and step
numbers independently of color.
