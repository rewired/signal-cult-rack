# Signal Cult shared kit governance

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/)

Develop the plugin in rewired/signal-cult-rack-plugin and the manuals in rewired/signal-cult-docs. Publish through rewired/signal-cult-rack. The root manifest controls the combined package, manuals and vX.Y.Z tags. Increment only the patch number for routine releases. Patchport has an independent manifest, Windows worker and patchport-vX.Y.Z tags.

## 1. Boundary: What Belongs in `kit/` vs. Plugin-Local

| Put in `signal-cult-rack/shared/kit/` | Keep Plugin-Local |
| --- | --- |
| Surface/accent palettes (`sc/palette.hpp`), brand headers/footers, procedural screws, `ThemeFramebuffer`, `OutputPort`, `PanelBase` | DSP engines (Drift sequencer, Filter Rite models, Video GPU shaders, Link networking, VST3 worker IPC) |
| Combined CV knob renderer (`drawCvKnob`), `CvKnobPair`, `DynamicCvKnob`, shared buttons/toggles/glass, unified `Plate` | Domain-specific widgets (Video `VideoPort` & `DigitalCableLayer`, Patchport `CvConnectionStrip`, Filter Rite curve display) |
| Brand fonts/SVGs (`Oxanium-SemiBold.ttf`, `signal-cult-*.svg`), `signal cult.vcvm`, `.clang-format` | Module-specific panel SVGs (`res/*.svg`), plugin manifests (`plugin.json`), module captures (`docs/captures/`) |
| Visual manual engine (`shell.in.html`, `manual.css`, `manual.js`, `tokens.css`, `build_manual.py`, `compact.py`, `check_manual.cjs`), `products.json` | Plugin manual content (`docs/manual.json`), interactive lab hooks (`docs/hooks.js`), custom `prepare.py`, `docs/check-extra.cjs` |

**Panel controls are shared from their first use.** Follow the [mandatory panel control review](PANEL-CONTROLS.md) before introducing any new control family, including pads and buttons. The two-consumer guideline below applies only to other reusable code.

**Rule of thumb:** If two or more Signal Cult plugins need the same widget, utility, CSS pattern, or QA check, extract it into `kit/` instead of duplicating it.

---

## 2. Integration

Edit shared/kit and its consumers on one branch. Test both products for UI changes. Pin only external dependencies. Keep website and manual generation on the local workstation. Run python tools/local_manuals.py --check from the assembled workspace.

## 3. Beta Breaking-Change Policy

Use `SignalCult` for the combined plugin. An early Video beta used the same ID. Keep old installations in separate profiles and never infer compatibility from that ID alone. Preserve personal files and settings. Do not add aliases or automatic converters.

During beta, schema and parameter unifications (such as moving to canonical `"screwAngles"`, `"accent"`, and native `CvKnobPair` Influence parameters) are preferred over long-lived compatibility hacks.

Whenever a change breaks existing patches in a plugin repo:
1. Update **all** affected demo, example, and tutorial patches (and their generators) in the same task.
2. Verify every updated patch in Rack (stopped state, Reset on beat 1, RUN toggle, PackOne GLUE real tokens, GOTO `Shift+1..0` shortcuts, 9-color Inklen cable palette).
3. Rebuild and verify the updated manual captures, online site, and offline HTML.
4. Document the breaking change and migration steps in the GitHub release notes.

---

## 4. Release checks

Require successful package and Rack tests at the exact release commit. Verify licenses, independent package contents, offline HTML, example ZIPs and the signal cult.vcvm preset. Check the existing public URLs in both directions. Never submit Patchport to the VCV Library.
