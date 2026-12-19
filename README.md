# Signal Cult for VCV Rack 2

**[Open the manuals and downloads](https://rewired.github.io/signal-cult-vcv/)**

Signal Cult brings sequencing, sound design and video synthesis into VCV Rack. Use Audio and Video in one patch, or use Link to play in time with another Rack session. The current plugin builds are for Windows x64.

| Project | Try it | Download |
| --- | --- | --- |
| [Audio](https://github.com/rewired/signal-cult-audio-vcv) | Write a sequence in [Drift’s Melody Lab](https://rewired.github.io/signal-cult-audio-vcv/drift/#lab) or compare 71 filters in [Filter Cult’s Listening Lab](https://rewired.github.io/signal-cult-audio-vcv/filtercult/#lab). Label an instrument row with [Plate](https://rewired.github.io/signal-cult-audio-vcv/plate/). | [Audio releases](https://github.com/rewired/signal-cult-audio-vcv/releases/latest) |
| [Video](https://github.com/rewired/signal-cult-video-vcv) | [Animate a scene with drums](https://rewired.github.io/signal-cult-video-vcv/#drum-visuals) or explore the fractal corridor in [The Architecture of Silence](https://rewired.github.io/signal-cult-video-vcv/#labyrinth). Preview a video row with [Plate](https://rewired.github.io/signal-cult-video-vcv/#Plate). | [Video releases](https://github.com/rewired/signal-cult-video-vcv/releases/latest) |
| [Link](https://github.com/rewired/signal-cult-link-vcv) | Send [16 CV values per cable](https://rewired.github.io/signal-cult-link-vcv/#poly) or polyphonic pitch, gates and triggers. [Test two computers on a LAN](https://rewired.github.io/signal-cult-link-vcv/#lan) with the [LAN16 test patches (ZIP)](https://github.com/rewired/signal-cult-link-vcv/releases/download/v0.0.4/SignalCultLink-0.0.4-LAN16.zip) and optional Ableton Link sync. Separate module banks with [Plate](https://rewired.github.io/signal-cult-link-vcv/#plate). | [Link preview](https://github.com/rewired/signal-cult-link-vcv/releases/tag/v0.0.4) |

**Optional plugin** · [Patchport](https://github.com/rewired/signal-cult-vst3-vcv) hosts VST3 instruments and effects in a separate package. Open the [visual manual](https://rewired.github.io/signal-cult-vst3-vcv/), [build a three-lane drum kit](https://rewired.github.io/signal-cult-vst3-vcv/#drums) or [download the GitHub release](https://github.com/rewired/signal-cult-vst3-vcv/releases/latest).

## About this repository

This repository hosts both the shared Signal Cult landing page and the shared **`kit/`** foundation consumed as a Git submodule (`shared/`) by all Signal Cult VCV Rack plugins:

- **`kit/cpp/include/sc/`** — Shared C++17 (and GNU++20-clean) UI, CV knob, panel brand, screw, and `Plate` headers.
- **`kit/docs/`** — Shared visual manual template engine (`build_manual.py`, `shell.in.html`, `tokens.css`, `manual.css`, `manual.js`, `check_manual.cjs`) and central product registry (`products.json`).
- **`kit/guidelines/`** — Binding [Plugin Architecture](kit/guidelines/PLUGIN-ARCHITECTURE.md), [Documentation Template](kit/guidelines/DOCS-TEMPLATE-GUIDE.md), and [Governance](kit/guidelines/GOVERNANCE.md) rules.

Each plugin publishes its own manual via `kit/docs/build_manual.py --site _site`. The previous `link/` path forwards readers to the [Link manual](https://rewired.github.io/signal-cult-link-vcv/) and preserves chapter links.

Run `python3 build_site.py --site _site` (or `--sync-root`) to rebuild the landing page from `index.in.html`, `site.base.css`, `kit/docs/tokens.css`, and `kit/docs/products.json`. `.github/workflows/pages.yml` deploys `_site/` to GitHub Pages without exposing `kit/`.

The site uses Oxanium SemiBold under the [SIL Open Font License](assets/Oxanium-OFL.txt).

## Patch previews

Use the arrows on the landing page to choose a performance. Press Play for an 18-second excerpt with sound. The videos contain flashing images. Each preview links to the full video on YouTube in a new tab and to a tutorial with the downloadable Rack patch. Each row in the examples section pairs the tutorial with its YouTube video. Keep the rows in the same order as the preview files in `site.js`.

Music, recordings and video excerpts © 2026 Signal Cult. All rights reserved. The excerpts are provided for demonstration only. See the [project notices](https://github.com/rewired/signal-cult-video-vcv/blob/main/NOTICES.md).
