# Panel control catalogue and review

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

This standard applies to Audio, Video, Link and Patchport, including first uses, new modules, expanders and custom controls drawn inside displays. Start with the interaction, then select an existing control. Do not design a new control family inside a module.

## Choose a control

| User intent | Shared contract | Reference |
| --- | --- | --- |
| Open, reload, edit or navigate | `sc::ui::PanelActionButton`, Material Symbols Sharp and a tooltip | SVG, Text Cue |
| Choose a technical value | E, recessed value and product-accented `expand_more` | Format Master |
| Select a resource or named property | C + E, same field with a leading symbol | Mesh, SVG, Shader Cult |
| Change a persistent mode | Named toggle with a readable state, no disclosure arrow | Shader Cult BUF A |
| Display a name, path or error | Passive readout, explicit actions in the resource menu | Mesh |
| Operate transport or a mixer | Round transport or compact channel controls, preserve the fader path and cable clearance | Drift, Blend+ |
| Adjust a modulated value | `addCvKnobPair` or `DynamicCvKnob`, reversible banks where applicable | SVG, Patchport |
| Play or recall a pad | Existing Scenes family is the reference. Reuse its interaction contract and extract a shared pad renderer before adding a new consumer. | Scenes, Scenes+, Scenes+16 |

Use [the architecture guide](PLUGIN-ARCHITECTURE.md) for sizing, palettes, component APIs and the icon mapping. Existing special-purpose implementations are migration references only. Do not clone them.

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
