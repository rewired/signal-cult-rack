# Signal Cult Plugin Architecture & UI Guidelines

These rules are **mandatory** for all Signal Cult VCV Rack plugins (`SignalCultAudio`, `SignalCultVideo`, `SignalCultLink`, `Patchport`, and any future Signal Cult plugins).

The shared foundation lives in rewired/signal-cult-rack/shared/kit. Use ../shared/kit from component Makefiles.

---

## 1. Mandatory Kit Consumption (No Local Forks)

- **MUST** include `shared/kit/mk/signal-cult.mk` from every plugin `Makefile` before `$(RACK_DIR)/plugin.mk`.
- **MUST** consume brand assets (`Oxanium-SemiBold.ttf`, full Sigil `signal-cult-light.svg` / `signal-cult-dark.svg` [`70×108` with open bottom port from `signal-cult_sigil_standard` / `_negativ`], and simplified Favicon `signal-cult-favicon-light.svg` / `signal-cult-favicon-dark.svg` [`100×100` without ports]) exclusively via `kit/assets/brand/` (synced automatically into `res/brand/` by `signal-cult.mk`). Do **not** use the simplified favicon in place of the full Sigil on panel headers or 4–8 HP `Plate` headers; reserve the simplified favicon exclusively for tiny marks `< 20 px` (such as the `13 px` panel footer or `2 HP` spacer plate). Do **not** maintain hand-copied fonts or signet SVGs in individual plugin repos.
- **MUST** use `#include <sc/ui.hpp>` (or granular `<sc/*.hpp>` headers) for:
  - Surface and accent palettes (`sc/palette.hpp`)
  - Screw angles, canonical `ModuleBase`, safe `findModule<T>`, `PropertyAction` undo, and `SchmittGate` (`sc/module.hpp`)
  - Theme-cached framebuffers (`sc::ui::ThemeFramebuffer`), panel headers/footers (`sc::ui::PanelBrand`), and procedural screws (`sc::ui::PanelScrew`) (`sc/brand.hpp`)
  - Grid constants, section cards, captions, `OutputPort`, and `PanelBase` (`sc/layout.hpp`)
  - Combined CV modulation knobs (`sc/cv_knob.hpp`)
  - Shared buttons, display glass, pill toggles, and safe tooltip owners (`sc/controls.hpp`)
  - The `Plate` row-divider module (`sc/plate.hpp`)
- **MUST NOT** fork or copy-paste local implementations of screws, palettes, brand headers, `OutputPort`, or CV knob renderers. If a genuinely reusable UI capability is missing, add it to `kit/cpp/include/sc/` first and bump the submodule.

---

## 2. Compiler, Portability & Real-Time Rules

- All headers in `kit/cpp/include/sc/` **MUST** compile cleanly with `-Wall -Wextra -Werror` under **both**:
  - `-std=c++17` (Video, Patchport, Drift)
  - `-std=gnu++20 -fno-char8_t -fno-finite-math-only` (FilterRite, Link)
- `kit/cpp/include/sc/` **MUST NOT** depend on Windows-only headers (`windows.h`, D3D11, WinSock, etc.).
- Real-time audio/video paths (`Module::process()`) **MUST** remain lock-free and allocation-free. Never allocate memory, acquire blocking mutexes, or perform file/network I/O on the DSP thread.
- Context-menu lambdas and `history::ModuleAction` undo/redo handlers **MUST** capture `int64_t moduleId` and resolve via `sc::findModule<T>(moduleId)`. Never capture raw `Module*` pointers across asynchronous UI callbacks.

---

## 3. Canonical Panel Geometry, Theme & Branding

- **Grid:** 15 Rack px per HP (`sc::ui::kHp`), 380 px height (`sc::ui::kPanelHeight`), header divider at `Y = 41.5` and footer divider at `Y = 355.5`. Use the shared panel profiles below for new and revised panel layouts.
- **Theme:** Follow Rack's global `rack::settings::preferDarkPanels`. Never add per-module theme enums or theme submenus. Keep control centers, hit areas, screw coordinates, and text baselines identical across Light and Dark.
- **Caching:** Wrap static NanoVG chrome (headers, footers, static labels, `Plate` faces) in `sc::ui::ThemeFramebuffer` so theme or revision changes invalidate cleanly without redrawing every frame.
- **Header & Footer:** Use `sc::ui::PanelBrand` (`30 px` signet + `Oxanium-SemiBold` `12.2 px` title at baseline `Y = 25.3`, tracking ≤ `0.8`; footer `13 px` signet + `Nunito-Bold` `7.5 px` uppercase product label).
- **Panel title color:** Across all Signal Cult Rack products, including Audio, Video, Link and Patchport, use the neutral theme text from `PanelBrand` (`panelGray(20, 244)`) for module names and suffixes. Apply this to expanders, panel studies and manual illustrations as well. Never tint titles with a product accent or a user-selected accent. Keep the Patchport host title neutral even when the display, connector and modulation arcs share a user-selected accent. Any departure from neutral text requires prior explicit agreement with the project owner and is limited to the Signal Cult grey/red brand palette. Preserve the official signet unchanged.
- **Signal Flow & Outputs:** Stack inputs (`sc::ui::InputPort`) vertically on the left with their labels and controls alongside. Stack outputs vertically on the right. Place the main output at the bottom right. For a stereo main output, keep L and R together at the bottom of the stack. Use a contrasting output surface (`#242425` Light / `#F3F3F0` Dark) using inverted-contrast `sc::ui::OutputPort` jacks.
- **Cable colors:** Use the nine-color [Signal Cult Inklen preset](../docs/signal%20cult.vcvm), in key order. The Video `DigitalCableLayer` reads the main colors from slots 5–9. IMAGE (magenta), DIST (orange) and VEC (turquoise) use a near-black contrast stripe (`#101012`), MASK (charcoal) uses off-white (`#eeeeee`), and CHANNEL (silver) uses dark violet (`#492252`). Each spiral has an 11:5 primary-to-contrast width ratio. Use two wide sleeve rings for IMAGE, two narrow for MASK, three narrow for DIST, one narrow for CHANNEL, and narrow–wide–narrow for VEC. The visual override leaves the stored Rack colors intact.
- **Video port rings:** Draw every video input and output in the primary color for its declared signal kind, using the same palette lookup as the digital cable layer. Keep a thin contrasting outline so charcoal and light gray are visible in both themes. Output rings are wider. Capture manual panels with the canonical nine-color palette.
- **Plug LEDs:** Signal Cult ports show a steady connection indicator in the cable's primary color. For typed video, use the primary color of the connected video signal. An incomplete connection has no light. Keep Rack's native stack visibility and implement this on the UI thread via `sc::ui::ConnectionPort`. Redraw the illuminated center above the digital plug artwork. Limit sag and shorten sleeves between nearby sockets so the cable retains a smooth bend and its ring pattern.

---

### Panel titles and clear drag areas

Always render module titles in lowercase, including acronyms, expander names and title suffixes. Examples include `score in`, `drift out` and `svg`. The separate format label `POLY` on Drift In and Drift Out is the explicit exception. Keep it uppercase in both themes. Preserve digits and symbols. Apply the same typography to panel studies and manual illustrations. This rule concerns the printed title only. Keep model IDs, browser names and the uppercase product wordmark unchanged.

Reserve the entire title bar above the divider at Y 41.5 for dragging the module in Rack. Only the printed title, signet and mounting screws belong here. Keep controls, displays, indicators and interactive overlays out of the title bar. No hit area may extend into the title bar. A drag starting on the signet, title or empty space must reach Rack's normal module drag handler.

Keep the footer below Y 355.5 clear of UI elements except passive [expander connection lights](PANEL-CONTROLS.md#expander-connection-lights) and their connecting line. Retain the standard printed branding and mounting screws. Place any dedicated chain handle in the panel body. Keep both bands free of invisible mouse targets.

### Panel grid profiles

| Rack pixels | Standard | Compact |
| --- | ---: | ---: |
| First row center | 66 | 66 |
| Row pitch | 38 | 32 |
| Available row centers | 8 | 9 |
| CV knob hit area | 30 × 30 | 30 × 30 |
| Icon button hit area | 24 × 24 | 24 × 24 |

Use Standard by default. Use Compact when the panel needs the extra row or when several controls share a panel with a resource browser or preview. Select the profile once per panel and calculate centers with `sc::ui::rowY(row, grid)`. Use a 12 px side inset. Use the same vertical jack layout on both grids. Check that plugs clear the adjacent controls. In both themes keep the same centers, target sizes and label baselines.

Reserve the first rows for resource selection and related actions on modules that load content. Put a preview or status display outside the patching column. Keep status text together in the panel body. Use SVG as the reference for a 16 HP Compact panel.

### Patching ergonomics and jack alignment

For adjacent I/O expanders, place IN directly left of the host and OUT directly right. Follow the [Score and Drift expander connection standard](PANEL-CONTROLS.md#expander-connection-lights) for naming, footer lights and link states.

Plan cable routes in the first panel sketch. Start with the connections people will use together. Leave room to insert and remove plugs, read labels and operate nearby controls with those cables in place.

Align jack centers within each vertical stack. When a row represents one track or channel, aim to carry its centerline across input banks, display rows, outputs and adjacent expanders. Give plug clearance, readable labels and access to controls priority when exact alignment would compromise them.

In dense banks, **alternate label placement to group related rows**. For example, put RUN and RST above their jacks and HOLD and FILL below theirs. The labels frame the two rows as one group while the jack centers stay on the grid. Repeat this pattern where it makes the grouping clearer. Keep each label close enough to its jack that the association is unambiguous.

Check a representative dense patch at 100% in Light and Dark. Trace a channel across the panel, repatch a jack and adjust its neighboring controls. For reversible CV banks, check both orientations.

### Reversible CV input banks

The default layout places CV inputs on the left. Users can reverse paired CV banks without moving fixed signal inputs, outputs or the main output at the bottom right. Use the same context menu for every vertical bank of paired CV inputs and Influence knobs on either grid. This includes Drift, Video and the dynamic Patchport banks. Leave fixed channel strips such as Blend and Blend+, unpaired inputs, transport controls, signal ports and outputs in place. Do not add panel switches.

| CV input position | Left endpoint | Fixed middle | Right endpoint |
| --- | --- | --- | --- |
| Left (B, default) | CV input | Label and value | Base and Influence |
| Right (C) | Base and Influence | Label and value | CV input |

Preserve row heights and panel widths. For example, Compact SVG uses X 31 and X 109 with text starting at X 49. Allow clearance for the entire ring at either endpoint. Move the original widgets together, including attribute overlays. Keep IDs, mappings, cables and parameter values intact.

Offer **CV input position → Left / Right** for the whole module. With multiple columns also offer **Bank 1**, **Bank 2** and so on from left to right, each with the same two choices. **Optimize for connected cables** samples each bank once on the UI thread. Count complete incoming CV cables by source jack position relative to the row midpoint. Ignore centered sources and unrelated ports. Choose the majority side independently per bank. Keep the current side on ties and empty banks. Moving modules and repatching never trigger a change.

Derive from `sc::ui::CvBankModule` and `sc::ui::CvBankPanel`. Chain their JSON, step and menu hooks. Call `registerCvRow(input, knobX, pair)` or pass the list of moving control widgets. Rows sharing the same left X form a bank. Keep the order stable across modes. The module saves up to 32 banks in the root integer `cvRightBanks`, low bit first, with zero omitted. Missing state defaults to left. Use one undoable property change per actual command. Redo restores the chosen sides without recounting cables.

### Panel displays

For every new or revised module, check whether a player can understand the internal process from the panel without opening the manual. Apply the [visibility review](PANEL-CONTROLS.md#make-internal-processes-visible) especially to panels with only jacks, knobs and labels. Add a schematic when it helps players understand the signal path, adjust the sound or image, or diagnose unexpected results. Simple modules whose controls already make the processing clear need no extra display.

Use [schematic displays](PANEL-CONTROLS.md#schematic-displays) to explain a mechanism or signal relationship, following Cone, Tape, Overchoir and String Rite. For [sequencer displays](PANEL-CONTROLS.md#sequencer-displays), follow Drift's stable track rows, pitch contours and independent indicators for selection, playback and gate activity. Keep displays in the panel body and apply the shared control review to interactive regions.

### Resource and management buttons

Use `sc::ui::PanelActionButton` for file, preset, editor and resource actions. Use a neutral matte face, a fine border, 3 px corners and 4 px gaps. Use 17 px icons centered in the 24 px square hit area. Hover strengthens the border and lifts the face tone. Press increases the contrast. Disabled buttons use muted ink and a quiet border, with a tooltip that gives the reason when it matters. Use a tooltip on every icon-only action and keep persistent modes or warnings discernible without relying on color.

Use the same [Material Symbols Sharp](DOCS-TEMPLATE-GUIDE.md#manual-interface-icons) outlines as the manuals at FILL 0, wght 400, GRAD 0 and opsz 40. Reuse the canonical assets in `kit/assets/manual-icons`. The Makefile stages the Rack set and its license in `res/panel-icons`.

| Action | Material symbol |
| --- | --- |
| Open, reload, save | `folder_open`, `refresh`, `save` |
| Import, export, remove | `upload_file`, `download`, `close` |
| Presets, browse, edit, copy, add | `library_books`, `search`, `edit`, `content_copy`, `add` |
| Settings, external editor, more actions | `tune`, `open_in_new`, `more_horiz` |
| Selection, morph, grouping, paint | `expand_more`, `animation`, `category`, `palette` |

Show the current name or value in a selector and use the trailing chevron to indicate the menu. Preserve the full value in the tooltip when the name extends beyond the field. Keep an action label visible when its icon has no established meaning or the action needs an explicit consequence. Prefer round Rack hardware buttons for transport and signal actions such as HOLD and GATE. Use the Scenes family for performance pads. Follow the [signal button and pad catalogue](PANEL-CONTROLS.md#signal-buttons-and-performance-pads).

### Panel selectors and button alignment

Follow the [control catalogue and required review](PANEL-CONTROLS.md) for every new or revised interactive area, including pads and controls drawn inside editors.

Use E for value selectors on every product. Show the current value on the recessed neutral surface and a right-aligned Material `expand_more` in the product accent. Use C + E for a recognisable resource, preset, grouping or paint menu. Add the leading symbol only when there is room for the value. Treat the whole field as one target. Show the full value on hover. A direct action has no disclosure arrow. Use a named toggle for persistent modes and keep passive status lines free of actions. Put destructive resource actions in the resource menu.

Use `sc::ui::PanelActionButton` or `drawPanelControl` for native controls that retain their own event handling. Align symbol, capital letters and arrow to one optical centerline. Leave 7 px between the leading 16 px symbol box and the text. In a standard icon selector the symbol is centered at X 12, the text starts at X 27 and its right edge stays at least 5 px clear of the chevron. Use 24 px standard height and 9.5 px Nunito Bold. Compact 20 px and existing mixer 14 px rows may omit the leading symbol. Preserve transport buttons, routing strips, drag behaviour and the established signal layout. Check both themes at 100% with short and long values.

## 4. Combined CV Knob Contract

Follow [native encoder sizes](PANEL-CONTROLS.md#native-encoder-sizes) on panels and in editors, manuals and 3D representations.

All CV-modulatable parameters follow the Signal Cult combined CV knob design (`styleguide/LEGENDE.md`):

- **Visuals (`sc::ui::drawCvKnob`):** 270° sweep (`7:30` to `4:30`). Center pointer shows saved Base value. With CV connected, render the modulation span as an accent arc (accent mixed 18% black) on a neutral track (`#303030` Dark / `#777777` Light, tinted 14% accent) and the effective value as a bright outlined live dot (bright accent mixed 32% white, `#262626` rim) with subtle radial glow. Without CV, keep the ring neutral and hide the live dot.
- **Interaction:**
  - Drag center vertically for saved **Base** (`0..100%`).
  - Drag outer ring vertically for signed **Influence** (`-100%..+100%`). Negative Influence reverses modulation.
  - Hold `Shift` for fine adjustment; double-click resets the dragged zone.
- **Native Parameter Modules (Audio, Video, and all future Rack-parameter modules):**
  - **MUST** use `sc::ui::addCvKnobPair(...)` (two stacked native `rack::app::Knob` widgets: `InfluenceRingKnob` + `BaseCenterKnob`) so **both** Base and Influence get native Rack Undo/Redo, MIDI/CV mapping, automation, tooltips, and double-click reset.
  - Do **not** store Influence in custom JSON arrays when a native Rack parameter can represent it.
- **Dynamic-Target Hosts (e.g., Patchport VST3 parameter slots):**
  - **MUST** use `sc::ui::DynamicCvKnob`, which shares `sc::ui::drawCvKnob()`, hit radii, drag sensitivity, Shift fine control, double-click reset, and `TooltipOwner`, and **MUST** record user edits through `history::ModuleAction` undo callbacks.

---

### Optional attribute controls

Use one panel-local `sc::ui::AttributeSwitch` and share its layer across all eligible rows.
Use `sc::ui::addAttributeKnobPair` to extend the native pair with a separate signed Amount
parameter (−1 to +1, default zero). Keep the center and both ring targets aligned. Preserve
CV visuals and native history. ATTR shows the attribute span in shared pink without a mono dot.
Place `AttributeCaption` below the fixed label for the CV readout, assignment diamond and source picker.
Switching layers must never change processing, automation or saved state.

Use `bindAttribute` with stable keys and module-relative accessors. Save `attributeToJson` under
the module's stable parameter key and restore with `attributeFromJson`. Version 1 stores source,
mode and bipolar flag. Rack stores Amount. Keep unknown source IDs on disconnect. Resolve against
the current provider schema outside process() and publish the resolved state safely.

Evaluate normalized Base plus the signed CV contribution before clamping. Supply that same raw
offset to the span preview. For normalized sample u and signed amount a, Add contributes a × u
(bipolar a × (u − 0.5)). Modulate CV contributes CV offset × a × u (bipolar uses 2u − 1).
Clamp once at the end. Missing sources contribute zero. Providers own data normalization and
thread synchronization. Dynamic hosts retain their existing callbacks until explicitly integrated.

## 5. Canonical State & JSON Schema

- **Screw angles:** Inherit from `sc::ModuleBase`. Angles are stored in radians `[0, 2π]` under top-level `"screwAngles"` and restored only when `savedId == id` (so duplicated or pasted modules receive fresh screw orientations). Do **not** save `"screws"` or degree-based `"angles"`.
- **Selectable accent colors:** Use `sc::kAccentColors` (`"red"`, `"yellow"`, `"green"`, `"blue"`, `"turquoise"`, `"purple"`), stored as canonical string ID `"accent"` in `dataToJson()` (or bound to a Rack parameter where automation is desired), edited via `sc::addAccentMenu()` with `sc::PropertyAction` undo.
- **Trigger & Gate thresholds:** Use `sc::SchmittGate` (`0.1 V` low / `1.0 V` high) for `CLK`, `RST`, `RUN`, and `GATE` inputs.
- **Plate module:** All Signal Cult `Plate` modules **MUST** use `sc::PlateModule` + `sc::ui::PlateWidget` from `sc/plate.hpp` (configuring `hp`, `showVerticalTitle`, product defaults, and optional video preview child widgets without duplicating the Plate implementation).

---

## 6. Code Formatting & CI Gate

- Copy or symlink `shared/kit/.clang-format` (LLVM style, 4 spaces, 110 columns) in every plugin repository.
- The monorepo **MUST** run the root plugin and Patchport workflows targeting VCV Rack SDK 2.6.6 (`win-x64`) with `submodules: true`, building `make`, `make dist`, and all automated C++ unit/regression tests.
- Every change to `kit/cpp/` **MUST** pass `make -C shared/kit/cpp/tests test` under both C++17 and GNU++20 before pushing.
