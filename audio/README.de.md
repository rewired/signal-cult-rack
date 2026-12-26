# Signal Cult Audio für VCV Rack

[← Signal Cult · Alle Handbücher und Downloads](https://docs.signal-cult.works/)

**Beta-Wechsel** · Audio, Video und Link verwenden gemeinsam die Plugin-ID `SignalCult`. Eine frühe Video-Version hatte dieselbe ID. Bewahre alte Projekte in einem separaten Rack-Profil auf. [Hinweise zum Wechsel](../README.md#breaking-beta-change).

> **Offene Beta · Vorerst nur für Windows x64** · **Transparenz** — Dieses Plugin wurde mit KI-Unterstützung programmiert.

**[Download](https://docs.signal-cult.works/#combined)** · [Handbücher](https://docs.signal-cult.works/audio/) · [English](README.md)

| Drift · Achtspur-Sequenzer · 68 HP · Drift In Poly + Drift Out Poly (8 HP + 8 HP) | Score · 40 HP | Filter Rite · 81 Filtermodelle · 30 HP |
| --- | --- | --- |
| <a href="https://docs.signal-cult.works/audio/drift/#all"><picture><source media="(prefers-color-scheme: light)" srcset="docs/drift/captures/page6.png"><img alt="Drift" src="docs/drift/captures/page0.png" width="480"></picture></a> | [![Score](docs/score/media/Score-dark.webp)](https://docs.signal-cult.works/audio/score/#score) | <a href="https://docs.signal-cult.works/audio/filtercult/#tour"><picture><source media="(prefers-color-scheme: light)" srcset="docs/filtercult/media/day.png"><img alt="Filter Rite" src="docs/filtercult/media/panel.png" width="480"></picture></a> |
| Schreib eine Melodie und lass eine zweite Stimme darauf antworten. Fixiere einzelne Noten und lass Drift den Rest auf acht Spuren variieren. | Spiele einen Akkord und schreibe den Rhythmus in OMN. | Von Ladder-Filtern und Lowpass-Gates über Vokalfilter und modale Resonatoren bis zu Spectral Freeze. Forme bis zu 16 Stimmen in Stereo. |
| [Modul erkunden](https://docs.signal-cult.works/audio/drift/#all) · [Melody Lab](https://docs.signal-cult.works/audio/drift/#lab) · [Patches](https://docs.signal-cult.works/audio/drift/#patch) | [Hörbeispiele](https://docs.signal-cult.works/audio/score/#score-play) · [Studio](https://docs.signal-cult.works/audio/score/#score-studio) · [OMN](https://docs.signal-cult.works/audio/score/#score-language) | [Modul erkunden](https://docs.signal-cult.works/audio/filtercult/#tour) · [Listening Lab](https://docs.signal-cult.works/audio/filtercult/#lab) · [Erster Patch](https://docs.signal-cult.works/audio/filtercult/#start) |

Setze [Filter Rite CV · 8 HP](https://docs.signal-cult.works/audio/filtercult/#control) direkt links neben Filter Rite, um Modelllisten durchzuschalten und A–D per CV zu modulieren.

## Im Browser anhören

**Filter Rite · [Alle 81 Filtermodelle anhören](https://docs.signal-cult.works/audio/filtercult/#lab)**

Lass im Listening Lab dieselbe Phrase im Loop laufen. Wechsle von **Acid Diode LP** zu **Vowel Formant** und dann zu **Modal Resonator**. Mit **Original** und **Filter** hörst du direkt, was jedes Modell mit dem Klang macht.

**Drift · [Stereo Canon](https://docs.signal-cult.works/audio/drift/#canon)**

Verfolge acht Töne von links nach rechts. Die zweite Stimme setzt zwei Schläge später ein, eine Oktave tiefer. Achte darauf, wie sich der Bass unter der wiederkehrenden Melodie bewegt.

## Signal Cult installieren

1. Lade das Windows-Plugin aus dem [aktuellen Release](https://docs.signal-cult.works/#combined) herunter.
2. Wähle in Rack **Help → Open user folder** und beende Rack. Kopiere die Datei mit der Endung `.vcvplugin` nach `plugins-win-x64`. Starte Rack neu und suche nach **Signal Cult Audio**.
3. Klicke mit der rechten Maustaste auf ein Modul und wähle **Manual**. Speichere für die Offline-Nutzung alle drei HTML-Dateien im selben Ordner.

Alle Beispiele verwenden den [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey). Für die [Filter-Cult-Patches](examples/filtercult) brauchst du zusätzlich VCV Free und MindMeld Modular. Die benötigten Module für Drift stehen im jeweiligen Tutorial. Wähle vor dem Start mit **RUN** dein Audiogerät und stelle die Lautstärke niedrig ein.

## Kabelfarben

[Lade das Preset **signal cult** herunter](https://raw.githubusercontent.com/rewired/signal-cult-rack/main/shared/kit/docs/signal%20cult.vcvm) und aktiviere im [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey) das Laden und Speichern von Farben und Tastenbelegungen. Lade dann `signal cult.vcvm` über das Preset-Menü des Moduls. Das ersetzt die globale Kabelpalette von Rack.

Die ersten vier Farben folgen **Omri Cohens Farbkonvention**. Signal Cult ergänzt fünf Farben für Video. Drücke beim Ziehen eines Kabels die passende Ziffer.

| Taste | Farbe | Signal | Taste | Farbe | Signal |
| --- | --- | --- | --- | --- | --- |
| 1 | Rot | Audio | 5 | Magenta | Video |
| 2 | Gelb | Tonhöhe (V/Okt.) | 6 | Anthrazit | Masken und Key |
| 3 | Grün | Modulation und sonstige CV | 7 | Orange | Distanzfelder |
| 4 | Blau | Clock, Gates und Trigger | 8 | Hellgrau | Farbkanäle und Alpha |
| | | | 9 | Türkis | Vektorszenen und Attribute |

## Selbst kompilieren

Öffne MSYS2 MinGW64 mit der [Rack-Entwicklungsumgebung](https://vcvrack.com/manual/Building), Python 3 und dem Rack SDK 2.6.6. Setze RACK_DIR auf den entpackten SDK-Ordner. Führe die Befehle im Projektverzeichnis aus.

```sh
make -j2
make dist
python -X utf8 docs/build.py --site _site
```

Das Plugin liegt in `dist/`. Mit `make manual` oder `python -X utf8 docs/build.py` erstellst du alle drei Offline-Handbücher und das Release-ZIP.

Drift, Score und Filter Rite verwenden jeweils eine `manual.json` im eigenen Verzeichnis unter `docs/`. Der [gemeinsame Leitfaden](../shared/kit/guidelines/DOCS-TEMPLATE-GUIDE.md) beschreibt, wie du Kapitel und interaktive Übungen ergänzt. Mit `python -X utf8 docs/build.py --manuals-only` erzeugst du die Offline-Handbücher. Mit installiertem Playwright prüfst du Drift über `node docs/check.cjs` und Filter Rite über `node docs/filtercult/check.cjs`. Prüfe nach dem Web-Build die Übersichtsseite mit `node docs/check-site.cjs`.

Der Offline-Build legt das ZIP mit den Beispielpatches, allen drei Handbüchern und `signal cult.vcvm` unter `release/v<Version>/` ab. Dort entstehen auch die separaten HTML-Downloads und `SHA256SUMS.txt`. Lege das fertige Plugin vor dem Build in diesen Ordner, damit seine Prüfsumme enthalten ist. `--site` erzeugt nur die Webfassung. [Tests](tests/README.md) · [Änderungen](CHANGELOG.md)

## Lizenz und Mitwirkende

Signal Cult Audio von Signal Cult. Der Code steht unter [GPL-3.0-or-later](LICENSE). Musik, Sequenzen, MIDI und Aufnahmen sind von der Softwarelizenz ausgenommen. Du darfst die Beispiele kostenlos herunterladen, abspielen, studieren und mit den Patches experimentieren. Vollständige, unveränderte offizielle Beispielpakete dürfen mit allen Urheber- und Lizenzhinweisen kostenlos weitergegeben werden, auch über die VCV Library. Für eine separate Veröffentlichung, Sampling oder kommerzielle Verwertung der mitgelieferten Musik und Aufnahmen ist eine eigene Erlaubnis erforderlich. Die GPL-Rechte am Code und an der technischen Verkabelung bleiben unberührt. Für Logos, Schriften und Screenshots gelten die [gesonderten Hinweise](NOTICES.md). Danke an VCV, die Oxanium-Autoren, Chris Wellons, Valley und Vult.

Schwesterprojekt · [Signal Cult Video](https://github.com/rewired/signal-cult-rack/tree/main/video)
