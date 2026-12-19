# Signal Cult Shared Kit (`kit/`)

Shared C++17 plugin foundation, brand assets, unified visual manual template engine, and engineering guidelines for all Signal Cult VCV Rack plugins.

## Contents

- `assets/brand/` — Canonical `Oxanium-SemiBold.ttf`, `signal-cult-dark.svg`, `signal-cult-light.svg`, and license notices.
- `cpp/include/sc/` — Header-only C++17 (and GNU++20-clean) UI and behavior library (`palette.hpp`, `module.hpp`, `brand.hpp`, `layout.hpp`, `cv_knob.hpp`, `controls.hpp`, `plate.hpp`, `ui.hpp`).
- `cpp/tests/` — Standalone compile & unit test suite verifying both C++17 and GNU++20 with `-Wall -Wextra -Werror`.
- `mk/signal-cult.mk` — Shared Makefile fragment adding `-I$(SC_KIT_DIR)/cpp/include` and syncing `res/brand/*`.
- `docs/` — Unified visual manual template (`shell.in.html`, `tokens.css`, `manual.css`, `manual.js`, `rack_json.js`), central `products.json`, `build_manual.py`, `compact.py`, Playwright QA gate `check_manual.cjs`, canonical `migration.html`, `signal cult.vcvm`, and self-test `fixture/`.
- `guidelines/` — Binding architecture, documentation, and governance rules:
  - [Plugin Architecture & UI Guidelines](guidelines/PLUGIN-ARCHITECTURE.md)
  - [Online Documentation & Website Template Guidelines](guidelines/DOCS-TEMPLATE-GUIDE.md)
  - [Shared Kit Governance & Workflow](guidelines/GOVERNANCE.md)

## Quick Integration in a Plugin Repo

1. Add `rewired/signal-cult-vcv` as a submodule at `shared/`:
   ```bash
   git submodule add https://github.com/rewired/signal-cult-vcv.git shared
   ```
2. In your plugin `Makefile` (before `include $(RACK_DIR)/plugin.mk`):
   ```makefile
   SC_KIT_DIR ?= shared/kit
   include $(SC_KIT_DIR)/mk/signal-cult.mk
   ```
3. In C++: `#include <sc/ui.hpp>`
4. Build & verify your manual:
   ```bash
   python3 shared/kit/docs/build_manual.py --config docs/manual.json --site _site --offline Manual.html
   node shared/kit/docs/check_manual.cjs --site _site --offline Manual.html
   ```
