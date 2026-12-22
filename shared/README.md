# Signal Cult for VCV Rack 2

**[Open the manuals and downloads](https://rewired.github.io/signal-cult-rack/)**

Signal Cult brings sequencing, sound design and video synthesis into VCV Rack. Use Audio and Video in one patch, or use Link to play in time with another Rack session. Download [Signal Cult 2.1.3](https://github.com/rewired/signal-cult-rack/releases/tag/v2.1.3) for Windows, macOS or Linux. Audio, Video and Link share one package (`SignalCult`) and keep their own manuals and patch downloads. Keep earlier builds for older projects.

| Project | Try it | Download |
| --- | --- | --- |
| [Audio](https://github.com/rewired/signal-cult-rack/tree/main/audio) | Write a sequence in [Drift’s Melody Lab](https://rewired.github.io/signal-cult-rack/audio/drift/#lab) or compare 71 filters in [Filter Cult’s Listening Lab](https://rewired.github.io/signal-cult-rack/audio/filtercult/#lab). Label an instrument row with [Plate 4P](https://rewired.github.io/signal-cult-rack/audio/#plate). | [Download Signal Cult](https://rewired.github.io/signal-cult-rack/#combined) |
| [Video](https://github.com/rewired/signal-cult-rack/tree/main/video) | [Play Tidal Memory with Islands](https://rewired.github.io/signal-cult-rack/video/#Islands). [Animate a scene with drums](https://rewired.github.io/signal-cult-rack/video/#drum-visuals) or explore the fractal corridor in [The Architecture of Silence](https://rewired.github.io/signal-cult-rack/video/#labyrinth). Preview a video row with [Plate 8P](https://rewired.github.io/signal-cult-rack/video/#Plate). | [Download Signal Cult](https://rewired.github.io/signal-cult-rack/#combined) |
| [Link](https://github.com/rewired/signal-cult-rack/tree/main/link) | Send [16 CV values per cable](https://rewired.github.io/signal-cult-rack/link/#poly) or polyphonic pitch, gates and triggers. [Test two computers on a LAN](https://rewired.github.io/signal-cult-rack/link/#lan) with the [LAN16 test patches](https://rewired.github.io/signal-cult-rack/link/#lan) and optional Ableton Link sync. Separate module banks with [Plate 2P](https://rewired.github.io/signal-cult-rack/link/#plate). | [Download Signal Cult](https://rewired.github.io/signal-cult-rack/#combined) |

**Optional plugin** · [Patchport](https://github.com/rewired/signal-cult-rack/tree/main/patchport) hosts VST3 instruments and effects in a separate package. Open the [visual manual](https://rewired.github.io/signal-cult-rack/patchport/), [build a three-lane drum kit](https://rewired.github.io/signal-cult-rack/patchport/#drums) or [download the GitHub release](https://github.com/rewired/signal-cult-rack/releases/tag/patchport-v2.0.42).

## About this repository

This directory contains the landing page and the common kit for the following products.

- **`kit/cpp/include/sc/`** — Shared C++17 (and GNU++20-clean) UI, CV knob, panel brand, screw, and `Plate` headers.
- **`kit/docs/`** — Shared visual manual template engine (`build_manual.py`, `shell.in.html`, `tokens.css`, `manual.css`, `manual.js`, `check_manual.cjs`) and central product registry (`products.json`).
- **`kit/guidelines/`** — Binding [Plugin Architecture](kit/guidelines/PLUGIN-ARCHITECTURE.md), [Documentation Template](kit/guidelines/DOCS-TEMPLATE-GUIDE.md), and [Governance](kit/guidelines/GOVERNANCE.md) rules.

## Developing a module

Start with the three guidelines above and shared/kit in this monorepo. Use the full 70 × 108 Sigil in the header and the small favicon in the footer. Check both CV drag regions with and without a cable in both themes. Save and reload a patch to check the controls, panel state and routing.

Write the English chapter first. Capture the full module in Rack at 2× in Light and Dark with no cables covering the controls. Keep the connected rack overview separate. A logo refresh only needs new module captures. Map every marker to its explanation and include a short exercise with a visible or audible result. Check zoom, search, downloads and navigation at 390 and 1440 pixels in the site and offline manual.

The [shared template](kit/guidelines/DOCS-TEMPLATE-GUIDE.md) builds the Video, Drift, Filter Cult, Link and Patchport manuals from a manual.json file per manual. The Audio and Video build commands also assemble the project site and release files. Use the shared helpers for galleries, comparison sliders, searchable choices, extra panel controls and Rack downloads. Keep DSP rendering, lesson content and product-specific interactions in project hooks. The [fixture](kit/docs/fixture/) exercises the extension points online and offline.

The previous `link/` path forwards readers to the [Link manual](https://rewired.github.io/signal-cult-rack/link/) and preserves chapter links.

Run `python3 build_site.py --site _site` (or `--sync-root`) to rebuild the landing page from `index.in.html`, `site.base.css`, `kit/docs/tokens.css`, and `kit/docs/products.json`. Generate all sites locally. Only the contents of `_site/` belong in a Pages deployment.

The site uses Oxanium SemiBold under the [SIL Open Font License](assets/Oxanium-OFL.txt).

## Patch previews

Use the arrows on the landing page to choose a performance. Press Play for an 18-second excerpt with sound. The videos contain flashing images. Each preview links to the full video on YouTube in a new tab and to a tutorial with the downloadable Rack patch. Each row in the examples section pairs the tutorial with its YouTube video. Keep the rows in the same order as the preview files in `site.js`.

Music, recordings and video excerpts © 2026 Signal Cult. All rights reserved. The excerpts are provided for demonstration only. See the [project notices](https://github.com/rewired/signal-cult-rack/blob/main/video/NOTICES.md).

### Local 3D tour

Run `python build_site.py --combined --site _site --sync-root` from shared. Serve the result over HTTP. The tour loads locally bundled code on approach. Reduced motion and unavailable WebGL use static chapters. The monitor plays a loop from the Fractal manual.

To rebuild the viewer, install the pinned dependencies with `npm ci --prefix ../../tools/landing-build` after copying tour/package*.json to that directory. Set NODE_PATH to its absolute node_modules directory and run `node tour/build.cjs`. For browser checks, set NODE_PATH to tools/browser-testing/node_modules and run `node tour/check.cjs http://127.0.0.1:8776/` against the local server. Keep the rebuilt files in assets/3d with the sources. The model uses Meshopt compression. Keep the [asset credits](assets/3d/CREDITS.md) with the site.

The 3D tour uses the patina finish by default. Append `?finish=clean` to the page URL before the fragment to load the original materials without requesting the three surface maps. If a map fails to load, the tour uses the original materials.
Run `node tour/generate-patina.cjs` from `shared/` with ImageMagick 7 on the path to regenerate the three WebP maps. The generator uses fixed seeds and requires no input images.
