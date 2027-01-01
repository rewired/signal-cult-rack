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

## Transport pads

Use `sc::ui::TransportPad` when a transport calls for illuminated performance pads.
The renderer is shared with Scenes (`sc::ui::PadArt`). Keep the original rubber,
lighting. The default target is 63 by 56 px. Use `setCompact()` for Tape's
two rows of three 31.5 by 28 px pads. Scale the rubber and hover outline
together. Center the 20 px icon or 12 px record dot at the target midpoint.
Only the rubber is clickable. Hover outlines the pad and the native parameter
tooltip names its action. A press depresses it, a latched selection lights it
and a waiting transport stays dim with WAIT on the separate status display.
Play changes to pause and direction reverses its arrow. No empty slots or
queued recalls apply.

Use native Rack switches for mapping, undo and reset. Click once to latch or
unlatch. Dragging does not trigger neighboring pads. Momentary actions end on
release even outside the target. There are no modifier actions. Tape uses
Play/Pause, Record, Overdub and Reverse latches. RUN gates playback while
retaining local pause. REC gates recording. DUB and REV invert their latches. RST or Home rewinds
on a rising edge. The six gates stay in the input column. Erase requires a continuous one-second hold, shows progress on the
display and cancels on early release. Module initialization clears the recording
and releases the latches. The passive diagram shows the changing tape path,
three heads and stereo levels together. It accepts no mouse gestures.

## Native encoder sizes

Choose a native size with `sc::ui::encoderGeometry` for the intended role. Keep the 30 px default for existing compact banks. The 36, 42, 54 and 78 px controls have independent cap, track and hit radii. For example, four auxiliary controls next to a 54 px Resonance control use the same 54 px geometry. Never enlarge a 36 px control to fill the slot. Keep bevels, pointer widths, marks and ring strokes optically consistent. Scaling the whole Rack viewport or a complete capture for display is fine.

Drag the cap for Base and the surrounding zone for signed Influence. Capture the selected zone until release. Shift adjusts finely. Double-click resets only that zone. Keep inaccessible controls disabled and show names, numeric values and signed amounts in the editor. Verify both drag zones, a negative modulation depth, neutral and patched states and clipping at both endpoints at 100% in Light and Dark. In manual overlays and 3D views use the same centers, native sizes and 270° travel. Scale the camera or the complete assembly for framing.

### Influence direction

The shared `InfluenceRingKnob` reads its signed depth directly from its parameter. Custom renderers and dynamic targets can supply `CvKnobVisualState::signedInfluence` to `drawCvKnob`. A plus or minus in the gap at six o'clock shows the saved direction, even with no cable or a clipped modulation range. Positive depth raises the value for positive CV, negative depth lowers it. The gap stays empty for zero, inactive, locked and direct controls. These marks have no separate hit area.

### Polyphonic CV ring display

Modules that supply per-channel CV values can register a dedicated parameter with `sc::ui::CvVoiceDisplay::configure(module, id)`. Keep its existing ID when migrating from the panel switch. After the base panel menu, call `sc::ui::CvVoiceDisplay::appendMenu(menu, module, id)`. The module context menu contains one checkable entry, **Show all CV channels on rings**. Leave the panel header clear. The choice supports undo, redo and patch recall. Randomization leaves it unchanged.

By default, supply the effective first value through `liveNorm`. When checked, supply effective values in cable order through `polyLiveNorms` and set `polyVoices` to the CV channel count. Keep the primary outlined live dot on top. Secondary channels use small white dots with a dark rim and no glow. Equal values overlap. A mono cable looks the same in both modes. Keep both drag zones and all signal processing unchanged.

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

## Trajectory display

Use `sc::ui::TrajectoryDisplay` for a passive, multi-path XY preview. Supply normalized coordinates, path brightness, colors, optional horizontal clipping and short channel labels. The shared meter and value controls cannot show a spatial history. The display has no hit area or gestures. Place selectors and a named freeze toggle outside it. Use identical glass and geometry in both themes. Draw an empty grid before samples arrive and a bright dot at each current point. A frozen display keeps the last history visible. Indicate the state on the toggle and label each trace so color is optional for identification. An optional underlay may paint the sampled input under the grid during a visible draw. Keep the path and texture transforms identical. Strange Pact uses a 272 × 150 px display and the standard 24 px action buttons. Map is a latched panel action with a selected state and an XY indicator when an input is available. The context menu sets brightness. Keep video outputs independent of the underlay. The Strange Pact Scars toggle uses the same shared latched button (44 x 24, between coupling and Freeze). Its active state enables shared XY feedback. Click again to disable and clear. The separate Show scar trails menu check controls visibility on the panel and flat XY images.

## Draggable display markers

Use `sc::ui::DisplayMarkerDrag` from `sc/display_marker_drag.hpp` over a marker row.
Supply signed pixels per parameter unit. Drag horizontally, Shift for fine
adjustment, double-click to reset or right-click for numeric entry. The Rack
tooltip names the parameter and shows its value. Keep rows distinct even
when markers coincide. Tape uses three 188 × 23 px rows, top to bottom in
head order, with the same geometry in both themes. Hollow dots indicate
muted heads. The entire row remains active during motion and at zero gain.

For snapped parameters, accumulate fractional drag movement until a full
step is reached. A new gesture clears the remainder. Tape uses one step
per 10 px for clocked heads. The 44 x 15 px shared selectors under the
head names show the selected note or Free. Double-clicking a clocked
marker restores Free. Each head retains its independent free position.

### Emissive instruments

Use PassiveDisplay::plot for the body and PassiveDisplay::emission for light on Rack layer 1.
Both passes use the same local box with a one-pixel inset clip. The display is passive, has no
gestures and cannot intercept cables. Leave emission empty for an unlit state. Keep values
available through labelled controls or a numeric readout independent of colour and room light.

### Cyclic CV ranges

Set `CvKnobVisualState::wrapsSpan` when a cyclic modulation range crosses the endpoints. Pass its high-side start as spanLow and its low-side end as spanHigh. The renderer draws both pieces on the normal 270-degree track. A whole cycle uses 0 to 1 without wrapping. The live dot follows the wrapped value and the pointer stays at the saved value. Keep the existing vertical center and Influence gestures and numeric parameter entry. Use a neutral track with no live dot when disconnected. Include units and the effective value in the display for users who cannot distinguish arc colors.

### Palette menus

Use a PanelActionButton with the palette symbol, a named target and a menu arrow.
Show the current RGB value in the tooltip. For the menu use
`sc::ui::palette::addColorEditor` from `sc/color_editor.hpp`.
The 190 px wide editor contains a live swatch, an editable RRGGBB field
(optional #) and Hue, Saturation and Brightness sliders. The numeric field
and named presets provide alternatives to identifying colors by sight.
Only complete hex entries apply. Sliders and the preview follow valid edits.
While typing, keep the field focused and preserve its text. Optional presets
use SwatchItem with a readable name. Keep the edit alive through the menu,
resolve the target by module ID, and group the changes into one undo step
when the menu closes. Scenes and AS-01 use this contract.

### Stepped CV selectors

Use `sc::ui::SteppedBaseCenterKnob` as the center in `addCvKnobPair`
for a short integer choice list. Use a snapped parameter with smoothing
disabled. Keep the standard 30 px target, outer signed Influence ring
and live dot. Small vertical drags accumulate until a step changes.
Shift gives fine motion. The pointer indicates the saved choice.
Place a named selector beside the knob for direct selection and show the effective choice in text even with CV.
AS-01 uses a separate Skip Off toggle for its graticule CV range.

### Logarithmic travel for physical units

Use LogBaseCenterKnob with addCvKnobPair on a continuous Hz or ms control.
Keep the standard geometry and the independent signed Influence ring. Drag the
centre up to increase frequency or time. Hold Shift for one tenth speed. Apply
travel() to the pointer, both span endpoints and all live dots in both themes.
A zero minimum uses a one-unit offset. Numeric entry, saved values, automation
and CV response stay in physical units. Read the value from the Rack tooltip.
