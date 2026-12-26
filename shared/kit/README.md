# Signal Cult Shared Kit (`kit/`)

Shared C++17 plugin foundation, brand assets, unified visual manual template engine, and engineering guidelines for all Signal Cult VCV Rack plugins.

## Contents

- `assets/brand/` — Canonical `Oxanium-SemiBold.ttf`, `signal-cult-dark.svg`, `signal-cult-light.svg`, and license notices.
- `cpp/include/sc/` — Header-only C++17 (and GNU++20-clean) UI and behavior library (`palette.hpp`, `module.hpp`, `brand.hpp`, `layout.hpp`, `cv_knob.hpp`, `controls.hpp`, `plate.hpp`, `ui.hpp`).
- `cpp/tests/` — Standalone compile & unit test suite verifying both C++17 and GNU++20 with `-Wall -Wextra -Werror`.
- `mk/signal-cult.mk` — Shared Makefile fragment adding `-I$(SC_KIT_DIR)/cpp/include` and syncing `res/brand/*`.
- `docs/` — Unified visual manual template (`shell.in.html`, `tokens.css`, `manual.css`, `manual.js`, `rack_json.js`), central `products.json`, `build_manual.py`, `compact.py`, Playwright QA gate `check_manual.cjs`, `signal cult.vcvm`, and self-test `fixture/`.
- `guidelines/` — Binding architecture, documentation, and governance rules:
  - [Plugin Architecture & UI Guidelines](guidelines/PLUGIN-ARCHITECTURE.md)
  - [Online Documentation & Website Template Guidelines](guidelines/DOCS-TEMPLATE-GUIDE.md)
  - [Shared Kit Governance & Workflow](guidelines/GOVERNANCE.md)

## Integration

Use the in-tree shared/kit from the root and ../shared/kit from components. Include its mk/signal-cult.mk before the Rack SDK plugin.mk and include <sc/ui.hpp>. Run python tools/local_manuals.py --check locally from the root.

## Browser panels

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Use [panel_svg.py](docs/panel_svg.py) to reduce a trusted Rack2Mesh layout with
`rack_layout(export)`. Keep the resulting geometry with the module's documentation.
Select the Base widget from each overlapping pair by its parameter ID. Pack the
module's original face SVGs with the kit marks using `pack()`. The function checks
the viewBox against the Rack dimensions and rejects embedded images.

Load [panel.js](docs/panel.js) before the product hook. `SCPanel.mount(host, layout)`
adds a vector panel with themed jacks, screws and branding. Optional screw angles
use radians. Register controls with `encoder()`, pass print rows to `labels()`
and add module-specific display graphics to `overlay`. Update the theme and
labels together. Use `serialize()` with the font declaration and license notices
for an independent SVG. From 2.1.4 onward, use the [tour exporter](docs/tour_panels/README.md) for the combined plugin. Keep the original Rack captures for visual comparison.

The [Filter Cult Listening Lab](../../audio/docs/filtercult/panel.js) uses
the panel print code and the 71 reference responses from the audio manual build.
To regenerate the standalone preview from the repository root, build the manual
first and run the following commands with the workspace browser dependencies.

```sh
python audio/docs/filtercult/build.py
python audio/docs/filtercult/panel_preview.py audio/build/FilterCult-Vector.html
node audio/docs/filtercult/check_panel.cjs audio/build/FilterCult-Vector.html
```

The test opens the exported SVGs offline at both theme settings. It also checks
label bounds, model selection, keyboard input and page width at 390 and 1440 px.

## Licensing

The original shared code and manual tooling use [GPL-3.0-or-later](LICENSE).
The creator also grants GPL-3.0-or-later for the [logo and favicon variants](assets/brand/Signal-Cult.txt).
The [Oxanium font](assets/brand/Oxanium-OFL.txt) uses OFL 1.1. Product notices cover captures, patches and recordings.

Run `python3 shared/kit/check_licenses.py dist/Plugin.vcvplugin` from a consumer
checkout with zstd on PATH. The checker also accepts a Patches or LAN16 ZIP.

See [Shared website components](website/README.md) for landing page templates and checks.
