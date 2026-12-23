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
  - `-std=gnu++20 -fno-char8_t -fno-finite-math-only` (FilterCult, Link)
- `kit/cpp/include/sc/` **MUST NOT** depend on Windows-only headers (`windows.h`, D3D11, WinSock, etc.).
- Real-time audio/video paths (`Module::process()`) **MUST** remain lock-free and allocation-free. Never allocate memory, acquire blocking mutexes, or perform file/network I/O on the DSP thread.
- Context-menu lambdas and `history::ModuleAction` undo/redo handlers **MUST** capture `int64_t moduleId` and resolve via `sc::findModule<T>(moduleId)`. Never capture raw `Module*` pointers across asynchronous UI callbacks.

---

## 3. Canonical Panel Geometry, Theme & Branding

- **Grid:** 15 Rack px per HP (`sc::ui::kHp`), 380 px height (`sc::ui::kPanelHeight`), header divider at `Y = 41.5`, footer divider at `Y = 355.5`, standard row pitch `38 px` starting at `Y = 66` (`sc::ui::rowY(row)`).
- **Theme:** Follow Rack's global `rack::settings::preferDarkPanels`. Never add per-module theme enums or theme submenus. Keep control centers, hit areas, screw coordinates, and text baselines identical across Light and Dark.
- **Caching:** Wrap static NanoVG chrome (headers, footers, static labels, `Plate` faces) in `sc::ui::ThemeFramebuffer` so theme or revision changes invalidate cleanly without redrawing every frame.
- **Header & Footer:** Use `sc::ui::PanelBrand` (`30 px` signet + `Oxanium-SemiBold` `12.2 px` title at baseline `Y = 25.3`, tracking ≤ `0.8`; footer `13 px` signet + `Nunito-Bold` `7.5 px` uppercase product label).
- **Signal Flow & Outputs:** Inputs on the left (`sc::ui::InputPort`), controls beside them, outputs on the right inside a contrasting surface (`#242425` Light / `#F3F3F0` Dark) using inverted-contrast `sc::ui::OutputPort` jacks.
- **Cable colors:** Use the nine-color [Signal Cult Inklen preset](../docs/signal%20cult.vcvm), in key order. The Video `DigitalCableLayer` reads the main colors from slots 5–9. IMAGE (magenta), DIST (orange) and VEC (turquoise) use a near-black contrast stripe (`#101012`), MASK (charcoal) uses off-white (`#eeeeee`), and CHANNEL (silver) uses dark violet (`#492252`). Each spiral has an 11:5 primary-to-contrast width ratio. Use two wide sleeve rings for IMAGE, two narrow for MASK, three narrow for DIST, one narrow for CHANNEL, and narrow–wide–narrow for VEC. The visual override leaves the stored Rack colors intact.
- **Video port rings:** Draw every video input and output in the primary color for its declared signal kind, using the same palette lookup as the digital cable layer. Keep a thin contrasting outline so charcoal and light gray are visible in both themes. Output rings are wider. Capture manual panels with the canonical nine-color palette.
- **Plug LEDs:** Signal Cult ports show a steady connection indicator in the cable's primary color. For typed video, use the primary color of the connected video signal. An incomplete connection has no light. Keep Rack's native stack visibility and implement this on the UI thread via `sc::ui::ConnectionPort`. Redraw the illuminated center above the digital plug artwork. Limit sag and shorten sleeves between nearby sockets so the cable retains a smooth bend and its ring pattern.

---

## 4. Combined CV Knob Contract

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
