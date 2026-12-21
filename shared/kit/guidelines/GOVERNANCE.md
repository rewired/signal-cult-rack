# Signal Cult Shared Kit Governance & Workflow

This document defines how `rewired/signal-cult-vcv/kit/` evolves alongside the Signal Cult plugin repositories (`signal-cult-audio-vcv`, `signal-cult-video-vcv`, `signal-cult-link-vcv`, `signal-cult-vst3-vcv`).

---

## Library version policy

Audio, Video and Link use the three-component Rack manifest version from 2.1.0 onward.
Increment the last number for routine updates to each plugin independently (2.1.1,
2.1.2 and so on). Change the middle number only for an agreed milestone. The first
number tracks the Rack ABI. Derive artifact names, manuals and release tags from
plugin.json. Historical download links and Patchport's independent schedule stay intact.

## 1. Boundary: What Belongs in `kit/` vs. Plugin-Local

| Put in `signal-cult-vcv/kit/` | Keep Plugin-Local |
| --- | --- |
| Surface/accent palettes (`sc/palette.hpp`), brand headers/footers, procedural screws, `ThemeFramebuffer`, `OutputPort`, `PanelBase` | DSP engines (Drift sequencer, Filter Cult models, Video GPU shaders, Link networking, VST3 worker IPC) |
| Combined CV knob renderer (`drawCvKnob`), `CvKnobPair`, `DynamicCvKnob`, shared buttons/toggles/glass, unified `Plate` | Domain-specific widgets (Video `VideoPort` & `DigitalCableLayer`, Patchport `CvConnectionStrip`, Filter Cult curve display) |
| Brand fonts/SVGs (`Oxanium-SemiBold.ttf`, `signal-cult-*.svg`), `signal cult.vcvm`, `migration.html`, `.clang-format` | Module-specific panel SVGs (`res/*.svg`), plugin manifests (`plugin.json`), module captures (`docs/captures/`) |
| Visual manual engine (`shell.in.html`, `manual.css`, `manual.js`, `tokens.css`, `build_manual.py`, `compact.py`, `check_manual.cjs`), `products.json` | Plugin manual content (`docs/manual.json`), interactive lab hooks (`docs/hooks.js`), custom `prepare.py`, `docs/check-extra.cjs` |

**Rule of thumb:** If two or more Signal Cult plugins need the same widget, utility, CSS pattern, or QA check, extract it into `kit/` instead of duplicating it.

---

## 2. Submodule Integration & Update Workflow

Every plugin repository embeds `https://github.com/rewired/signal-cult-vcv.git` as a Git submodule at `shared/`:

```bash
# Initial setup in a plugin repo
git submodule add https://github.com/rewired/signal-cult-vcv.git shared
```

### Standard Change Flow
1. **Edit in `signal-cult-vcv/kit/`** (C++ headers, docs template, brand assets, or guidelines).
2. **Verify `kit/` directly before pushing:**
   - C++ compile + unit tests (C++17 & GNU++20): `make -C kit/cpp/tests RACK_DIR=<path> test`
   - Docs fixture build + Playwright QA gate:
     ```bash
     python kit/docs/build_manual.py --config kit/docs/fixture/manual.json --site build/kit-fixture-site --offline build/kit-fixture-offline.html
     node kit/docs/check_manual.cjs --site build/kit-fixture-site --offline build/kit-fixture-offline.html --extra kit/docs/fixture/check-extra.cjs
     ```
3. **Commit and push `signal-cult-vcv`** (`main` branch).
4. **Bump the submodule in each target plugin repo:**
   ```bash
   git -C shared fetch origin
   git -C shared checkout origin/main
   git add shared
   ```
5. **Rebuild & verify the consumer plugin** (`make`, C++ tests, `build_manual.py`, `check_manual.cjs`) before committing the submodule bump.
6. **GitHub Actions requirement:** Every workflow (`plugin.yml`, `manual.yml`) **MUST** check out with `submodules: true`.

---

## 3. Beta Breaking-Change Policy

During beta, schema and parameter unifications (such as moving to canonical `"screwAngles"`, `"accent"`, and native `CvKnobPair` Influence parameters) are preferred over long-lived compatibility hacks.

Whenever a change breaks existing patches in a plugin repo:
1. Update **all** affected demo, example, and tutorial patches (and their generators) in the same task.
2. Verify every updated patch in Rack (stopped state, Reset on beat 1, RUN toggle, PackOne GLUE real tokens, GOTO `Shift+1..0` shortcuts, 8-color Inklen cable palette).
3. Rebuild and verify the updated manual captures, online site, and offline HTML.
4. Document the breaking change and migration steps in the GitHub release notes.

---

## 4. Release & Audit Checklist

For Audio, Video and Link, require a successful [Rack test and package verification](../../.github/RACK-TESTS.md) for the release commit. Use its verified-plugins artifact for publication.

Before tagging a release in any Signal Cult repository:
- [ ] `shared/` submodule points to a pushed commit on `rewired/signal-cult-vcv` `main` (never an unpushed local commit).
- [ ] Zero local forks of `sc::*` UI primitives, `Oxanium-SemiBold.ttf`, `signal-cult-*.svg`, `manual.css`, `manual.js`, `migration.html`, or `signal cult.vcvm`.
- [ ] `plugin.yml` (Win-x64 build + C++ tests) and `manual.yml` (`--site _site` + `check_manual.cjs` + Pages deploy) pass cleanly.
- [ ] Offline HTML manual built via `build_manual.py --offline`, checked via `check_manual.cjs`, and verified inside the extracted Patches ZIP alongside `signal cult.vcvm`.
- [ ] Landing page (`signal-cult-vcv`) `products.json` and links verified in both directions.
