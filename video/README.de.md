# Signal Cult Video · 70 Module für Videosynthese direkt in VCV Rack

**Pitch Halo** · Mit V/OCT und Gate zeichnest du bis zu 16 Stimmen als bewegte Pianorolle. Wähle einen von acht Stilen. Trace zeichnet Änderungen von Farbe, Breite und Bewegung entlang jeder Note auf. Verbinde IMAGE mit Monitor oder verarbeite die Noten über VEC und Vector Render weiter.

**Scenes in 2.2.0** · Mit [drei Beispielpatches](../docs/scenes/TUTORIAL.md) kannst du Bilder über Drift umschalten, eine Drift-Bank über Scenes auswählen oder Ebenen mit Blend+ überblenden. Dafür brauchst du [Signal Cult 2.2.0](../docs/2.2.0.md).

**[Tidal Memory](docs/Tidal%20Memory.md) · 0.9.13** · Islands verfolgt zusammenhängende Flächen in einer wachsenden Reaction-Diffusion-Maske. Time Field verzögert die Farben jeder Insel, während Relief die Oberfläche bei jeder Kick anhebt. Den Patch gibt es in allen vier Kapiteln.

**[Molten Tide](docs/Molten%20Tide.md) · 0.9.12** · Relief beleuchtet Höhenkarten und RGB-Normalen. Verbinde Reaction Diffusion OUT mit HGT und bewege AZIMUTH. OUT, NORM, DIFF, SPEC und SHADE sind separate Videoausgänge. Den Demo-Patch findest du in den Kapiteln Relief und Reaction Diffusion.

**[Cellular Current](docs/Cellular%20Current.md) · 0.9.11** · Reaction Diffusion erzeugt aus internen oder externen Startbildern sieben Wachstumsmuster. Flow Field erzeugt Vektoren und liest Gradienten, Konturen und Winkel aus Bildern. FLOW bewegt die Simulation oder richtet die Kacheln im Tile Sampler aus. Den Patch findest du in beiden Kapiteln des visuellen Handbuchs.

**[Quarter Turn](docs/Quarter%20Turn.md) · 0.9.10** · [Video Quantizer](https://docs.signal-cult.works/video/#VideoQuantizer) reduziert RGB, Helligkeit oder einen einzelnen Kanal auf 2–64 Stufen. [Tile Sampler](https://docs.signal-cult.works/video/#TileSampler) liest sechs Maps pro Kachel aus. Für Vierteldrehungen verbindest du den Graustufenausgang von Noise mit dem Quantizer, wählst vier Stufen und patchst LOW auf ROT. HIGH auf SCL ergibt vier Größen oberhalb von null.

[Plate](https://docs.signal-cult.works/video/#Plate) · Die neue 8-HP-Platte zeigt das Videosignal direkt an der beschrifteten Reihe im Hoch- oder Querformat.

[← Signal Cult · Alle Handbücher und Downloads](https://docs.signal-cult.works/)

**Beta-Wechsel** · Audio, Video und Link verwenden gemeinsam die Plugin-ID `SignalCult`. Eine frühe Video-Version hatte dieselbe ID. Bewahre alte Projekte in einem separaten Rack-Profil auf. [Hinweise zum Wechsel](../README.md#breaking-beta-change).

**Musik und Bild entstehen in Echtzeit im selben VCV-Rack-Patch.** Öffne mit der Kick eine Maske, zeichne eine Wellenform auf dem Vektorskop oder mische das letzte Bild ins nächste.

**[Download](https://github.com/rewired/signal-cult-video-vcv/releases/latest)** · [Visuelles Handbuch](https://docs.signal-cult.works/video/) · [Deutsche Anleitung](HANDBUCH.de.md) · [English](README.md)

> **Offene Beta · Testpakete für Windows, macOS und Linux** · **Transparenz** — Dieses Plugin wurde mit KI-Unterstützung programmiert.

**[Theia Bridge](https://docs.signal-cult.works/video/#Splice) ist experimentell.** Mit Theia 2.0.0 und 2.1.0 getestet. Die Bridge prüft beide Richtungen getrennt. Änderungen an der Bilddarstellung können Rack zum Absturz bringen. Vor dem Test mit [Tape Loop](docs/Tape%20Loop.vcv) eine Kopie speichern. Nur für Live-Bilder.

**Videoexport und Clips unter Windows** · Für den Export benötigt Recorder `ffmpeg.exe`. Für Videoclips und animierte GIFs in Media installiere auch `ffprobe.exe` zum Auslesen der Metadaten. Die [offizielle FFmpeg-Downloadseite](https://ffmpeg.org/download.html) verlinkt [Windows-Builds von Gyan](https://www.gyan.dev/ffmpeg/builds/). Entpacke das ZIP „release essentials“. Füge den vollständigen Pfad zum entpackten Ordner `bin` deinem Windows-Benutzerpfad `Path` hinzu. Öffne ein neues Terminal und prüfe mit `ffmpeg -version` und `ffprobe -version`, ob beide Programme gefunden werden. Starte Rack neu.

**Pingpong** · Schalte LOOP ein und wähle per Rechtsklick auf Media **Ping-pong loop**. Bild und Clipton laufen von IN nach OUT und zurück. **Pulses per clip** gilt für eine Richtung. Bei 32 Pulsen und 80 BPM dauert der ganze Durchlauf 48 Sekunden. PLAYHEAD CV steuert die Position weiterhin direkt. FFmpeg lädt frühere Bilder im Hintergrund. Bei mehr als 2.073.600 Pixeln nutzt Pingpong eine kleinere Live-Vorschau (1280 × 720 bei UHD). Der Offline-Recorder liest die Originalbilder in voller Auflösung.

**Ton aus Media** · Verbinde OUT mit Recorder VIDEO sowie L und R mit L/MONO und R. Recorder nimmt weiterhin Stereo auf. Media liest bei bekannter Clipdauer die erste Tonspur. Mono liegt an beiden Buchsen an, Surround wird für L/R auf Stereo gemischt. POLY liefert die einzelnen Kanäle bis 7.1. Mit [VCV Split](https://library.vcvrack.com/Fundamental/Split) kannst du sie einzeln bearbeiten.

**PipeWire für Linux** · Verbinde einen Videoausgang mit Video Send und gib der Quelle einen eindeutigen Namen. Wähle die Quelle in Video Receive und verbinde OUT mit Monitor. PipeWire und ein Sitzungsmanager wie WirePlumber müssen laufen. Auf kompatiblen EGL-Systemen zeigt das Modul DMA-BUF an. Bei GLX oder inkompatiblen Treibern nutzt es gemeinsamen Speicher (SHM). Beide Wege übertragen BGRA mit Alphakanal.

**Syphon für macOS** · Native Builds für Intel und Apple Silicon enthalten Syphon. Verbinde einen Videoausgang mit Video Send und wähle den Namen im Syphon-Client. Für den Empfang wählst du in Video Receive einen Server und verbindest OUT mit Monitor. Active sender bleibt bis zur Trennung beim ersten verfügbaren Server. Verwende eindeutige Namen.

**Spout für Windows** · Video Send gibt das Bild über Spout aus. Wähle in Video Receive einen Sender und verbinde OUT mit Monitor. Spout ist direkt einkompiliert. Eine separate Spout-DLL ist nicht erforderlich.

## Renderleistung

Aktiviere im Kontextmenü von [Format Master](https://docs.signal-cult.works/video/#FormatMaster) **GPU profiling**. Öffne das Menü während der Wiedergabe erneut, um die GPU-Zeit jedes Moduls mit der Zeit einschließlich seiner Eingänge zu vergleichen. **Half-size live canvas** halbiert Breite und Höhe der Live-Vorschau. Die Auflösung des Offline-Exports bleibt erhalten. Pattern kennzeichnet die reduzierte Vorschaugröße mit **Live 1/2**. Die Zähler unter **Decode** zeigen direkte Uploads, Pool-Nutzung und zusätzliche Speicheranforderungen. Für jedes Media-Modul siehst du die Dekodier- und Upload-Bildrate, übersprungene Bilder und die mittlere Lesezeit.

Media konvertiert geeignetes BT.709-Material mit 4:2:0 und begrenztem Wertebereich automatisch auf der GPU, auch in der Pingpong-Vorschau. Für RGB-Interpolation schaltest du **Native BT.709 4:2:0** aus. Bestehende Takes behalten ihren gespeicherten Pfad. Der Softwaredecoder nutzt standardmäßig Auto. Du kannst auch 4 oder 6 Threads wählen. Das experimentelle **D3D11VA** nutzt unter Windows P010 für geeignete 10-Bit-HEVC-Clips außerhalb von Pingpong. Wähle diese Optionen vor der Aufnahme.

## Drei Musikvideos aus VCV Rack

**Achtung, die Videos enthalten Lichtblitze.** Ein Klick auf das Bild öffnet das Stück auf YouTube. Im Tutorial kannst du einen kurzen Ausschnitt in Stereo hören und den Patch Szene für Szene nachvollziehen.

| [Blacker Vespers](https://youtu.be/p4tpD6cu3o8) | [Druckkammer](https://youtu.be/Yor1v_KSNAs) | [The Architecture of Silence](https://youtu.be/JnArLdIyt3c) |
| --- | --- | --- |
| [![Blacker Vespers](docs/vespers/part4.jpg)](https://youtu.be/p4tpD6cu3o8) | [![Druckkammer](docs/druckkammer/part6.jpg)](https://youtu.be/Yor1v_KSNAs) | [![The Architecture of Silence](docs/labyrinth/part4.jpg)](https://youtu.be/JnArLdIyt3c) |
| Sieh zu, wie sich die Wellen falten und im Feedback Spuren hinterlassen. | Bau aus einfachen Formen einen Pilz vor dem Brandenburger Tor. | Fliege durch einen fraktalen Korridor und beobachte, wie die Snare den Würfel dreht. |
| [Tutorial](https://docs.signal-cult.works/video/#blacker) · [Patch](docs/vespers/Blacker%20Vespers.vcv) | [Tutorial](https://docs.signal-cult.works/video/#druckkammer) · [Patch](docs/druckkammer/Druckkammer.vcv) | [Tutorial](https://docs.signal-cult.works/video/#labyrinth) · [Patch](docs/labyrinth/The%20Architecture%20of%20Silence.vcv) |

## Dein erstes Bild

1. Lade das Windows-Plugin aus dem [aktuellen Release](https://github.com/rewired/signal-cult-video-vcv/releases/latest) herunter. Dort findest du auch das Offline-Handbuch als HTML-Datei und die Beispielpatches als ZIP.
2. Wähle in Rack **Help → Open user folder** und beende Rack. Kopiere die Datei mit der Endung `.vcvplugin` nach `plugins-win-x64` und starte Rack neu.
3. Füge **Pattern** und **Monitor** hinzu. Wähle in Pattern **Rings** und verbinde **OUT** mit **IN** am Monitor. Magentafarbene Ringe kennzeichnen die Bildbuchsen. Drehe **Speed** über den Nullpunkt, um die Bewegung umzukehren.

Die Buchsenringe zeigen die Grundfarbe des Signaltyps. Die Stecker-LED leuchtet bei vollständig verbundenem Kabel konstant in dessen Grundfarbe.

Installiere für die Beispiele den [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey). Öffne [Rings.vcv](Rings.vcv). Ein zweites Pattern verformt die Ringe über **Warp**. Drehe das Feedback zurück und beobachte, welche Spuren der vorherigen Bilder verschwinden.

## Kabelfarben

[Lade das Preset **signal cult** herunter](https://raw.githubusercontent.com/rewired/signal-cult-rack/main/video/docs/signal%20cult.vcvm) und aktiviere im [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey) das Laden und Speichern von Farben und Tastenbelegungen. Lade dann `signal cult.vcvm` über das Preset-Menü des Moduls. Das ersetzt die globale Kabelpalette von Rack.

Die ersten vier Farben folgen **Omri Cohens Farbkonvention**. Signal Cult ergänzt fünf Farben für Video. Drücke beim Ziehen eines Kabels die passende Ziffer.

| Taste | Farbe | Signal | Taste | Farbe | Signal |
| --- | --- | --- | --- | --- | --- |
| 1 | Rot | Audio | 5 | Magenta | Video |
| 2 | Gelb | Tonhöhe (V/Okt.) | 6 | Anthrazit | Masken und Key |
| 3 | Grün | Modulation und sonstige CV | 7 | Orange | Distanzfelder |
| 4 | Blau | Clock, Gates und Trigger | 8 | Hellgrau | Farbkanäle und Alpha |
| | | | 9 | Türkis | Vektorszenen und Attribute |

## Im visuellen Handbuch ausprobieren

- [Drum Visuals](https://docs.signal-cult.works/video/#drum-visuals) · Bringe mit Kick, Snare und Hi-Hat Bewegung ins Bild.
- [SDF-Workshop](https://docs.signal-cult.works/video/#sdf) · Kombiniere Formen, schneide Löcher aus und erzeuge Masken aus Konturen.
- [Fractal](https://docs.signal-cult.works/video/#Fractal) · Wähle eine Fraktalfamilie und fliege mit der Kamera hindurch.
- [Recorder](https://docs.signal-cult.works/video/#Recorder) · Nimm eine Performance mit Stereoton auf und rendere sie offline. Wähle im Format Master Projektordner, Ausgabeformat und **Save and render**. Drücke am Recorder zum Starten und Stoppen jeweils **REC / STOP**. Für den Videoexport muss FFmpeg im PATH liegen.

Per Rechtsklick auf ein Signal-Cult-Modul und **Manual** öffnest du das passende Kapitel. Die [deutsche Anleitung](HANDBUCH.de.md) beschreibt die Module, die Aufnahme und den Build im Detail.

## Einen Musikpatch abspielen

Die drei Musikpatches nutzen **Drift** aus [Signal Cult Audio](https://github.com/rewired/signal-cult-rack/tree/main/audio). Installiere vor dem Öffnen die im jeweiligen Tutorial verlinkten Module. Wähle dein Audiogerät, springe mit **Umschalt+1** zum Monitor und drücke **RUN**. Für einen Neustart halte die Wiedergabe an und tippe auf **RST**.

## Quellcode und Testprogramme

Für den Handbuchbau nach dem Klonen Git LFS installieren und `git lfs pull` ausführen. Die [Renderer-Tests](tools/Renderers.md) laufen getrennt vom veröffentlichten Plugin.

## Lizenz und Quellen

Für Signal Cult Video gilt die GNU General Public License in Version 3 oder einer späteren Version ([GPL-3.0-or-later](LICENSE)). Die [Lizenz- und Quellenhinweise](NOTICES.md) erläutern, welche Bestandteile die Lizenz abdeckt und welche Bedingungen für Material Dritter gelten.

Rack Component Library © 2016–2023 [VCV](https://vcvrack.com/), [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/). Die Abbildungen zeigen unter anderem Buchsen mit zusätzlichen Signalringen und nummerierte Bedienhinweise.

**Musik und Aufnahmen © 2026 Signal Cult.** Die Softwarelizenz schließt alle Kompositionen und Tonaufnahmen aus. Das gilt auch für die musikalischen Sequenzen in den Patches und die Tonspuren der Videos. Du darfst die Beispiele kostenlos herunterladen, abspielen, studieren und mit den Patches experimentieren. Vollständige, unveränderte offizielle Beispielpakete dürfen mit allen Urheber- und Lizenzhinweisen kostenlos weitergegeben werden, auch über die VCV Library. Für eine separate Veröffentlichung, Sampling oder kommerzielle Verwertung der mitgelieferten Musik und Aufnahmen ist eine eigene Erlaubnis erforderlich. Die GPL-Rechte am Code und an der technischen Verkabelung bleiben unberührt. Siehe [Nutzungsrechte](NOTICES.md#music).

[Changelog](CHANGELOG.md) · [Signal Cult Audio](https://github.com/rewired/signal-cult-rack/tree/main/audio)
