# Signal Cult Audio for VCV Rack

[← Signal Cult · All manuals and downloads](https://docs.signal-cult.works/)

**Development build** · Explore spectral synthesis with Overchoir and coupled oscillators with Strange Pact. Use AMP and CONE together for speaker feedback, record loops with Tape or drive Dust, Decay and Corrupt from Imprint in the [Particles suite](../particles/).

**Combined beta** · Audio, Video and Link now ship together as **Signal Cult** (`SignalCult`). Install the combined package once. This directory contains the Audio source and manual. Standalone builds are for development only.

Use the example patches from this revision. Earlier personal patches, presets and takes may need to be recreated. Keep a backup of your original files and the matching old builds.

> **Open beta** · **Transparency** — This plugin was coded with AI assistance.

**[Signal Cult](https://docs.signal-cult.works/)** · [Manuals](https://docs.signal-cult.works/audio/) · [Deutsch](README.de.md)

| Drift · Eight-track sequencer · 68 HP · Drift In Poly + Drift Out Poly (8 HP + 8 HP) | Score · 40 HP | Filter Rite · 81 filter models · 30 HP |
| --- | --- | --- |
| <a href="https://docs.signal-cult.works/audio/drift/#all"><picture><source media="(prefers-color-scheme: light)" srcset="docs/drift/captures/page6.png"><img alt="Drift" src="docs/drift/captures/page0.png" width="480"></picture></a> | [![Score](docs/score/media/Score-dark.webp)](https://docs.signal-cult.works/audio/score/#score) | <a href="https://docs.signal-cult.works/audio/filtercult/#tour"><picture><source media="(prefers-color-scheme: light)" srcset="docs/filtercult/media/day.png"><img alt="Filter Rite" src="docs/filtercult/media/panel.png" width="480"></picture></a> |
| Write a melody and let a second voice answer it. Pin the notes you want to keep and let Drift vary the rest across eight tracks. | Play a chord and write the rhythm in OMN. | From transistor ladders and lowpass gates to vowel filters, modal resonators and Spectral Freeze. Shape up to 16 voices in stereo. |
| [Panel tour](https://docs.signal-cult.works/audio/drift/#all) · [Melody Lab](https://docs.signal-cult.works/audio/drift/#lab) · [Patches](https://docs.signal-cult.works/audio/drift/#patch) | [Listen](https://docs.signal-cult.works/audio/score/#score-play) · [Studio](https://docs.signal-cult.works/audio/score/#score-studio) · [OMN](https://docs.signal-cult.works/audio/score/#score-language) | [Panel tour](https://docs.signal-cult.works/audio/filtercult/#tour) · [Listening Lab](https://docs.signal-cult.works/audio/filtercult/#lab) · [First patch](https://docs.signal-cult.works/audio/filtercult/#start) |

Add [Filter Rite CV · 8 HP](https://docs.signal-cult.works/audio/filtercult/#control) directly to the left of Filter Rite to step through tagged model lists and modulate A–D. The [Step editor](https://docs.signal-cult.works/audio/filtercult/#browser) also works without the expander.

## Listen in your browser

**Filter Rite · [Hear all 81 filter models](https://docs.signal-cult.works/audio/filtercult/#lab)**

Loop one phrase in the Listening Lab. Switch from **Acid Diode LP** to **Vowel Formant**, then try **Modal Resonator**. Use **Original** and **Filter** to hear what each model changes.

**Drift · [Stereo Canon](https://docs.signal-cult.works/audio/drift/#canon)**

Follow eight notes from left to right. The second voice enters two beats later, an octave lower. Listen for the moving bass underneath the repeating melody.

## Install Signal Cult

1. Choose the combined `SignalCult` build matching your Rack platform and architecture.
2. In Rack, choose **Help → Open user folder** and quit Rack. Copy the packed `.vcvplugin` to the matching `plugins-<platform>-<architecture>` folder, restart Rack and search for **Signal Cult**.
3. Right-click a module and choose **Manual**. For offline use, save all three Audio HTML files in the same folder.

All examples use [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey). The [Filter Rite patches](examples/filtercult) also need VCV Free and MindMeld Modular. Check the dependencies in each Drift tutorial. Select your audio device and start at low volume before pressing **RUN**.

## Cable colors

[Download the **signal cult** preset](https://raw.githubusercontent.com/rewired/signal-cult-rack/main/shared/kit/docs/signal%20cult.vcvm) for [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey). Enable loading and saving colors and key mappings in Inklen, then load `signal cult.vcvm` from the module’s preset menu. This replaces Rack’s global cable palette.

The first four colors follow **Omri Cohen’s cable color convention**. Signal Cult adds five colors for video. Press a number while dragging a cable.

| Key | Color | Signal | Key | Color | Signal |
| --- | --- | --- | --- | --- | --- |
| 1 | Red | Audio | 5 | Magenta | Video |
| 2 | Yellow | Pitch (V/oct) | 6 | Charcoal | Masks and key |
| 3 | Green | Modulation and other CV | 7 | Orange | Distance fields |
| 4 | Blue | Clock, gates and triggers | 8 | Light gray | Color channels and alpha |
| | | | 9 | Turquoise | Vector scenes and attributes |

## Component development build

Use the [Rack toolchain](https://vcvrack.com/manual/Building) in MSYS2 MinGW64 with Python 3 and Rack SDK 2.6.6. Point RACK_DIR at the extracted SDK. Run these component commands from audio/.

```sh
make -j2
make dist
python -X utf8 docs/build.py --site _site
```

Find the plugin in `dist/`. Run `make manual` or `python -X utf8 docs/build.py` to build all three offline manuals and the release ZIP.

Drift, Score and Filter Rite each use a `manual.json` in their own directory under `docs/`. Follow the [shared template guide](../shared/kit/guidelines/DOCS-TEMPLATE-GUIDE.md) to add chapters or interactive exercises. Run `python -X utf8 docs/build.py --manuals-only` for offline HTML. With Playwright installed, run `node docs/check.cjs` for Drift and `node docs/filtercult/check.cjs` for Filter Rite. Check the hub with `node docs/check-site.cjs` after building the site.

The offline build writes the patches ZIP with all three Audio manuals and `signal cult.vcvm` to `release/v<version>/`. It also writes the standalone HTML downloads and `SHA256SUMS.txt` there. Place the built plugin in that folder first to include its checksum. `--site` builds only the web edition. [Tests](tests/README.md) · [Changelog](CHANGELOG.md)

## License and credits

Signal Cult Audio by Signal Cult. Code is licensed under [GPL-3.0-or-later](LICENSE). Music, sequences, MIDI and recordings are excluded from the software license. You may play, study and experiment with the examples. Anyone, including the VCV Library, may distribute complete, unmodified official example packages free of charge with all notices intact. Separate publication, sampling and commercial use of the supplied music and recordings require permission. See [notices](NOTICES.md) for graphics, fonts and screenshot credits. Thanks to VCV, the Oxanium authors, Chris Wellons, Valley and Vult.

Sister project · [Signal Cult Video](https://github.com/rewired/signal-cult-rack/tree/main/video)
