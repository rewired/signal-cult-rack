# Signal Cult Video · 45 Module für Videosynthese direkt in VCV Rack

[← Signal Cult · Alle Handbücher und Downloads](https://rewired.github.io/signal-cult-vcv/)

**Ältere Patches öffnen** · Audio 0.0.9 und Video 0.9.1 ändern die Plugin-IDs. Sichere deine Dateien, installiere für gemischte Patches beide neuen Plugins und öffne das [Offline-Migrationswerkzeug](docs/Signal%20Cult%20Migration.html) aus dem entpackten Patches-ZIP. [Anleitung auf Englisch](CHANGELOG.md).

**Musik und Bild entstehen in Echtzeit im selben VCV-Rack-Patch.** Öffne mit der Kick eine Maske, zeichne eine Wellenform auf dem Vektorskop oder mische das letzte Bild ins nächste.

**[Download](https://github.com/rewired/signal-cult-video-vcv/releases/latest)** · [Visuelles Handbuch](https://rewired.github.io/signal-cult-video-vcv/) · [Deutsche Anleitung](HANDBUCH.de.md) · [English](README.md)

> **Offene Beta · Vorerst nur für Windows x64** · **Transparenz** — Dieses Plugin wurde mit KI-Unterstützung programmiert.

**[Theia Bridge](https://rewired.github.io/signal-cult-video-vcv/#Splice) ist experimentell.** Das Modul greift auf interne Darstellungsfunktionen von Theia 2.0.0 zu. Updates können die Verbindung unterbrechen. Vor dem Test mit [Tape Loop](docs/Tape%20Loop.vcv) eine Kopie speichern. Nur für Live-Bilder.

**Spout für Windows** · Video Send gibt das Bild über Spout aus. Wähle in Video Receive einen Sender und verbinde OUT mit Monitor. Die Spout-Bibliothek ist im Plugin enthalten.

## Drei Musikvideos aus VCV Rack

**Achtung, die Videos enthalten Lichtblitze.** Ein Klick auf das Bild öffnet das Stück auf YouTube. Im Tutorial kannst du einen kurzen Ausschnitt in Stereo hören und den Patch Szene für Szene nachvollziehen.

| [Blacker Vespers](https://youtu.be/p4tpD6cu3o8) | [Druckkammer](https://youtu.be/Yor1v_KSNAs) | [The Architecture of Silence](https://youtu.be/JnArLdIyt3c) |
| --- | --- | --- |
| [![Blacker Vespers](docs/vespers/part4.jpg)](https://youtu.be/p4tpD6cu3o8) | [![Druckkammer](docs/druckkammer/part6.jpg)](https://youtu.be/Yor1v_KSNAs) | [![The Architecture of Silence](docs/labyrinth/part4.jpg)](https://youtu.be/JnArLdIyt3c) |
| Sieh zu, wie sich die Wellen falten und im Feedback Spuren hinterlassen. | Bau aus einfachen Formen einen Pilz vor dem Brandenburger Tor. | Fliege durch einen fraktalen Korridor und beobachte, wie die Snare den Würfel dreht. |
| [Tutorial](https://rewired.github.io/signal-cult-video-vcv/#blacker) · [Patch](docs/vespers/Blacker%20Vespers.vcv) | [Tutorial](https://rewired.github.io/signal-cult-video-vcv/#druckkammer) · [Patch](docs/druckkammer/Druckkammer.vcv) | [Tutorial](https://rewired.github.io/signal-cult-video-vcv/#labyrinth) · [Patch](docs/labyrinth/The%20Architecture%20of%20Silence.vcv) |

## Dein erstes Bild

1. Lade das Windows-Plugin aus dem [aktuellen Release](https://github.com/rewired/signal-cult-video-vcv/releases/latest) herunter. Dort findest du auch das Offline-Handbuch als HTML-Datei und die Beispielpatches als ZIP.
2. Wähle in Rack **Help → Open user folder** und beende Rack. Kopiere die Datei mit der Endung `.vcvplugin` nach `plugins-win-x64` und starte Rack neu.
3. Füge **Pattern** und **Monitor** hinzu. Wähle in Pattern **Rings** und verbinde **OUT** mit **IN** am Monitor. Rote Ringe kennzeichnen die Videobuchsen. Drehe **Speed** über den Nullpunkt, um die Bewegung umzukehren.

Installiere für die Beispiele den [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey). Öffne [Rings.vcv](Rings.vcv). Ein zweites Pattern verformt die Ringe über **Warp**. Drehe das Feedback zurück und beobachte, welche Spuren der vorherigen Bilder verschwinden.

## Kabelfarben

[Lade das Preset **signal cult** herunter](https://raw.githubusercontent.com/rewired/signal-cult-video-vcv/main/docs/signal%20cult.vcvm) und aktiviere im [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey) das Laden und Speichern von Farben und Tastenbelegungen. Lade dann `signal cult.vcvm` über das Preset-Menü des Moduls. Das ersetzt die globale Kabelpalette von Rack.

Die ersten vier Farben folgen **Omri Cohens Farbkonvention**. Signal Cult ergänzt vier Farben für Video. Drücke beim Ziehen eines Kabels die passende Ziffer.

| Taste | Farbe | Signal | Taste | Farbe | Signal |
| --- | --- | --- | --- | --- | --- |
| 1 | Rot | Audio | 5 | Violett | Video |
| 2 | Gelb | Tonhöhe (V/Okt.) | 6 | Anthrazit | Masken und Key |
| 3 | Grün | Modulation und sonstige CV | 7 | Rotorange | Distanzfelder |
| 4 | Blau | Clock, Gates und Trigger | 8 | Hellgrau | Farbkanäle und Alpha |

## Im visuellen Handbuch ausprobieren

- [Drum Visuals](https://rewired.github.io/signal-cult-video-vcv/#drum-visuals) · Bringe mit Kick, Snare und Hi-Hat Bewegung ins Bild.
- [SDF-Workshop](https://rewired.github.io/signal-cult-video-vcv/#sdf) · Kombiniere Formen, schneide Löcher aus und erzeuge Masken aus Konturen.
- [Fractal](https://rewired.github.io/signal-cult-video-vcv/#Fractal) · Wähle eine Fraktalfamilie und fliege mit der Kamera hindurch.
- [Recorder](https://rewired.github.io/signal-cult-video-vcv/#Recorder) · Nimm eine Performance mit Stereoton auf und rendere sie offline. Wähle im Format Master Projektordner, Ausgabeformat und **Save and render**. Drücke am Recorder zum Starten und Stoppen jeweils **REC / STOP**. Für den Videoexport muss FFmpeg im PATH liegen.

Per Rechtsklick auf ein Signal-Cult-Modul und **Manual** öffnest du das passende Kapitel. Die [deutsche Anleitung](HANDBUCH.de.md) beschreibt die Module, die Aufnahme und den Build im Detail.

## Einen Musikpatch abspielen

Die drei Musikpatches nutzen **Drift** aus [Signal Cult Audio](https://github.com/rewired/signal-cult-audio-vcv). Installiere vor dem Öffnen die im jeweiligen Tutorial verlinkten Module. Wähle dein Audiogerät, springe mit **Umschalt+1** zum Monitor und drücke **RUN**. Für einen Neustart halte die Wiedergabe an und tippe auf **RST**.

## Quellcode und Testprogramme

Für den Handbuchbau nach dem Klonen Git LFS installieren und `git lfs pull` ausführen. Die [Renderer-Tests](tools/Renderers.md) laufen getrennt vom veröffentlichten Plugin.

## Lizenz und Quellen

Das kostenlose Plugin nutzt die [VCV-Ausnahme für nicht kommerzielle Plugins](https://vcvrack.com/manual/PluginLicensing). Die Commons Clause schränkt den Verkauf ein. Vor einem kostenpflichtigen Vertrieb ist die Lizenzfrage erneut zu prüfen.

Für den eigenen Code, die Grafiken, die Anleitungstexte und den technischen Aufbau der Beispielpatches gilt wie beim [OFX-Projekt](https://github.com/rewired/signal-cult) die [BSD 3-Clause License mit Commons Clause 1.0](LICENSE). [Die Musik ist ausgenommen](NOTICES.md#music). Die Commons Clause schränkt den Verkauf ein. Die Weitergabe des Rack-Plugins erfolgt kostenlos. Die [Quellen und Drittanbieterhinweise](NOTICES.md) gelten zusätzlich für die dort aufgeführten Bestandteile.

Rack Component Library © 2016–2023 [VCV](https://vcvrack.com/), [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/). Die Abbildungen zeigen unter anderem Buchsen mit zusätzlichen Signalringen und nummerierte Bedienhinweise.

**Musik und Aufnahmen © 2026 Signal Cult. Alle Rechte vorbehalten.** Die Softwarelizenz schließt die Kompositionen und Aufnahmen von „Blacker Vespers“, „Druckkammer“ und „The Architecture of Silence“ aus. Das gilt auch für die musikalischen Sequenzen in den Patches und die Tonspuren der Videos. Du kannst die Tutorials abspielen und die Patches in Rack ausprobieren.

[Changelog](CHANGELOG.md) · [Signal Cult Audio](https://github.com/rewired/signal-cult-audio-vcv)
