# Panel control catalogue and review

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

This standard applies to Audio, Video, Link and Patchport, including first uses, new modules, expanders and custom controls drawn inside displays. Start with the interaction, then select an existing control. Do not design a new control family inside a module.

Before placing controls, review [patching ergonomics and jack alignment](PLUGIN-ARCHITECTURE.md#patching-ergonomics-and-jack-alignment), including how to group paired rows with alternating labels.

Check module names and suffixes in both themes against the [panel title color rule](PLUGIN-ARCHITECTURE.md). Keep them neutral and independent of control accents.

## Expander connection lights

Use `sc::ui::addDockLight` at both ends of a Score or Drift connection. The passive LED is centered 10 px from the adjoining edge at Y 359. A live link lights both dots and joins them with a 2 px line. Disconnection, a mismatched model or bypass extinguishes the line. The line makes the state readable without relying on color. The indicator has no hit area or gesture.

## Choose a control

| User intent | Shared contract | Reference |
| --- | --- | --- |
| Open, reload, edit or navigate | `sc::ui::PanelActionButton`, Material Symbols Sharp and a tooltip | SVG, Text Cue |
| Choose a technical value | E, recessed value and product-accented `expand_more` | Format Master |
| Select a resource or named property | C + E, same field with a leading symbol | Mesh, SVG, Shader Rite |
| Change a persistent mode | Named toggle with a readable state, no disclosure arrow | Shader Rite BUF A |
| Display a name, path or error | Passive readout, explicit actions in the resource menu | Mesh |
| Operate transport or a mixer | Round transport or compact channel controls, preserve the fader path and cable clearance | Drift, Blend+ |
| Adjust a modulated value | `addCvKnobPair` or `DynamicCvKnob`, reversible banks where applicable | SVG, Patchport |
| Play or recall a pad | Existing Scenes family is the reference. Reuse its interaction contract and extract a shared pad renderer before adding a new consumer. | Scenes, Scenes+, Scenes+16 |

Use [the architecture guide](PLUGIN-ARCHITECTURE.md) for sizing, palettes, component APIs and the icon mapping. Existing special-purpose implementations are migration references only. Do not clone them.

## Native encoder sizes

Choose a native size with `sc::ui::encoderGeometry` for the intended role. Keep the 30 px default for existing compact banks. The 36, 42, 54 and 78 px controls have independent cap, track and hit radii. For example, four auxiliary controls next to a 54 px Resonance control use the same 54 px geometry. Never enlarge a 36 px control to fill the slot. Keep bevels, pointer widths, marks and ring strokes optically consistent. Scaling the whole Rack viewport or a complete capture for display is fine.

Drag the cap for Base and the surrounding zone for signed Influence. Capture the selected zone until release. Shift adjusts finely. Double-click resets only that zone. Keep inaccessible controls disabled and show names, numeric values and signed amounts in the editor. Verify both drag zones, a negative modulation depth, neutral and patched states and clipping at both endpoints at 100% in Light and Dark. In manual overlays and 3D views use the same centers, native sizes and 270� travel. Scale the camera or the complete assembly for framing.

### Influence direction

The shared `InfluenceRingKnob` reads its signed depth directly from its parameter. Custom renderers and dynamic targets can supply `CvKnobVisualState::signedInfluence` to `drawCvKnob`. A plus or minus in the gap at six o'clock shows the saved direction, even with no cable or a clipped modulation range. Positive depth raises the value for positive CV, negative depth lowers it. The gap stays empty for zero, inactive, locked and direct controls. These marks have no separate hit area.

### Polyphonic CV display switch

Use `sc::ui::CvVoiceSwitch::configure(module, id)` with a dedicated parameter and place a `CvVoiceSwitch` via `createParamCentered`. A 58 by 24 px target contains a 56 by 20 px face. The whole face responds to a click. An open white circle and CV 1 indicate the default channel 1 display. A filled white dot and CV ALL indicate all channels. Text and shape distinguish the two states in Light and Dark. The Rack parameter provides a tooltip, undo, redo and patch recall. Exclude it from randomization. This setting affects the display alone.

For CV 1 supply the effective first value through `liveNorm`. In CV ALL supply effective values in cable order through `polyLiveNorms` and set `polyVoices` to the CV channel count. Keep the primary outlined live dot on top. Secondary channels use small white dots with a dark rim and no glow. Equal values overlap. A mono cable looks the same in both modes. Keep both drag zones unchanged.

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

Use \`sc::rhythmEditor\` from Studio or a track action. The 936 × 596 modal
scales uniformly. It uses shared panel buttons in both themes and four rows
of 16 numbered 52 × 51 cells. Click to cycle normal x, accent X, soft o and
rest -. Click a dim cell or use −/+ to set 1–64 steps. Follow Length uses
the source count. Follow Meter toggles vertical guides. Gold indicates a
bar and white a group. The underline and step number show playback.
Fit to Bar divides a bar equally. Rotate wraps and Duplicate caps at 64.
Clear resets the cells. HITS and Euclidean Fill replace the active mask.
Copy and Paste transfer a fixed grid via the text clipboard. Beat and Swing
Grid are global. Apply or Enter commits one undoable edit. Cancel or Escape
discards it. Off restores source timing. Preserve letter states and step
numbers independently of color.

## Passive instrument displays

Use `sc::ui::PassiveDisplay` from `sc/passive_display.hpp` for live plots without gestures.
Set the widget bounds in panel coordinates. The kit supplies display glass and clips the plot
one pixel inside the frame. Use a dark-surface palette in both themes, keep text at least
six pixels from the edge and label states in words. Use position or shape alongside colour.
Provide a stable browser preview and explain the readouts in the manual. The display has no
hit area, scrolling or drag behaviour. Publish a bounded snapshot from DSP without locks,
allocation or waiting. Keep rendering and formatting on the UI thread.
