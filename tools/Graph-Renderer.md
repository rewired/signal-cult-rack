# Offline-Renderer für Rack-Modulketten

Der **Recorder** kann Takes direkt im normalen Rack aufnehmen und exportieren. Im Format Master über **Set project folder…** den Basisordner wählen. Bei grüner LED im Master **OUTPUT** und **Save and render** einstellen. Mit **REC / STOP** am Recorder starten und stoppen. Für spätere Exporte **Render take** anklicken. Unter dem Patchnamen liegen Aufnahmen in `Takes`, fertige Videos in `Videos` und Arbeitsdateien in `Temp`. Frühere Aufnahmen über **Project folder → Select take…** im Format Master laden. Dafür ist kein separater Testhost erforderlich. Die Anleitung steht im [Handbuch](../HANDBUCH.de.md#recorder).

## Optionaler Testhost

Der Windows-Testhost lädt eine unveränderte JSON-Patchdatei und die dazugehörigen Plugins in einem eigenen Profil. Er registriert keinen Audio-Hardwaretreiber. Der normale Rack-Prozess und das installierte Signal-Cult-Plugin bleiben unverändert.

## Einen Ausschnitt berechnen

Im Video-Projekt mit MinGW g++, Rack SDK 2.6.6, Rack 2.6.6, FFmpeg mit HEVC-NVENC und einer kompatiblen NVIDIA-GPU arbeiten. Der lokale Standardpfad für Rack kann mit `-Rack` überschrieben werden. Die verwendeten Drittanbieter-Plugins müssen im Rack-Benutzerprofil installiert sein. Nur vertrauenswürdige Patches und Plugins laden. Alle beteiligten Plugins führen nativen Code aus.

```powershell
./tools/build_graph.ps1 -Sdk $sdk
./tools/render_graph.ps1 -Job ./build/vespers-new -Patch './docs/vespers/Blacker Vespers.vcv'
./tools/render_graph.ps1 -Job ./build/architecture-new -Patch './docs/labyrinth/The Architecture of Silence.vcv'
python tests/check_graph.py ./build/vespers-new ./build/architecture-new
```

Der Jobordner muss bei der ersten Aufnahme neu sein. Die Skripte kopieren die für den Patch benötigten Plugins in das isolierte Profil. Für neue Aufnahmen erzeugt der Testhost `performance.sctake`. Diese einzelne Datei kann direkt im Recorder geöffnet werden. Für alte Zehn-Sekunden-Benchmarks liest der Testhost weiterhin `performance.scgraph` mit der zugehörigen Patchdatei. Die Profile enthalten lokale Drittanbieter-Plugins und sind nur für lokale Tests vorgesehen.

Mit `-Seconds 12.5` lässt sich die Dauer frei vorgeben. Die Voreinstellung des Testskripts beträgt zehn Sekunden. Für eine Aufnahme ohne Export `-Modes capture` angeben. Um denselben Take nachträglich zu rendern, `-Patch` weglassen und `-Modes 1080p,4k` verwenden. Bestehende Videos werden nicht überschrieben. Das Skript schreibt je Durchlauf ein Protokoll und die Rack-Meldungen in den Jobordner.

## Funktionsweise

Der Offline-Host lädt den gespeicherten Zustand, prüft die Anzahl der Module und Kabel und sucht genau einen Signal-Cult-Recorder. Von dessen Eingängen verfolgt er Videokabel rückwärts über die tatsächlichen Portverbindungen. Gemeinsame Quellen werden nur einmal registriert. Die Wiedergabe verwendet die Videoknoten des Plugins mit ihren regulären Shadern, ihrer Zwischenspeicherung und ihrem Bildgedächtnis. Die interne Qualität jedes Moduls bleibt auf dem gespeicherten Wert.

Für die zwei Demos setzt der Host die erste PatchMaster-Kachel auf RUN und lässt RST los. Die Rack-Engine berechnet die gewählte Dauer mit 48 kHz. Der Mitschnitt umfasst Stereo am Recorder, die Anzahl und Werte der Kanäle aller verbundenen Signaleingänge im Videozweig sowie die Ausgangsstellung und Änderungen der Parameter. Der Start erfolgt aus dem gespeicherten Patchzustand. Die Aufnahme ist eine neue Ausführung des Stücks. Zufallsabhängige Ereignisse können sich zwischen zwei Aufnahmen unterscheiden.

Jede Auflösung läuft in einem frischen Prozess. Der Host lädt die Patchstruktur, speist die aufgezeichneten Signalwerte in die Videomodule ein und verarbeitet jeden Samplezeitpunkt bis zum nächsten Bild. Die Instrumente müssen dabei keine neue Performance erzeugen. Das erste Bild liegt auf Sample 0. Bei 24 fps liegen die folgenden Bilder im Abstand von 2.000 Samples. Die Ausgabegröße überschreibt die Projektauflösung im Renderkontext. Die Ausgabe verwendet HEVC 10 Bit 4:4:4, BT.709, NVENC P3 CQ 16 und AAC Stereo mit 48 kHz.

## Messung und Grenzen

`total_s` beginnt beim Eintritt in den Graph-Job nach dem Start des Hosts und Laden der Plugins und des Patches. Beim Export umfasst die Zeit Graphsuche, Lesen und Prüfen des Takes, Initialisierung, Verarbeitung, Shader, GPU-Auslesen, Übergabe an FFmpeg und Fertigstellen der MP4 mit Ton. Die reine Aufnahme ist eine eigene Messung. Die Fortschrittszeiten beziehen sich nur auf die Bildschleife. Die Gesamtdauer eines Skriptaufrufs kann durch den Windows-Prozessstart und das Laden der Plugins erheblich länger sein.

Der Testhost erwartet feste Verkabelung und einen Recorder. Die Aufnahme im Recorder läuft bis zum Stopp. Der Recorder speichert die gewählte Bildrate im Take und verarbeitet die Spuren mit begrenztem Arbeitsspeicher. Er verarbeitet unterschiedliche Anordnungen von prozeduralen Signal-Cult-Videomodulen, auch Verzweigungen und mehrere Ausgänge. Die Tests decken zwei konkrete Patches ab. Media und Take Lab im Videoweg werden abgewiesen. Dynamisches Umstecken, Live-Hardware, freie Startpunkte in einem laufenden Stück und Bild-zu-CV-Rückkopplung in die Audio-Engine sind nicht abgedeckt. Bei anderen Transportmodulen ist die Startlogik im Host anzupassen. Der bisherige V1-Renderer für feste Pattern-Feedback-Takes bleibt separat nutzbar.

## Messung am 18. Dezember 2026

GeForce RTX 2070, Treiber 610.88, Rack 2.6.6, lokaler Signal-Cult-Video-Build 2.0.7.2, DriftLab 2.0.0.8. Je ein Lauf ab RUN, inklusive Ton. Die Zeit der Bildschleife enthält die Verarbeitung der Steuersignale, das Rendern, GPU-Auslesen und das Schreiben an FFmpeg. Die Gesamtzeit enthält zusätzlich unter anderem Initialisierung und Abschluss.

| Stück | Aufnahme in s | Ausgabe | Bildschleife in s | Davon Bildberechnung, Farbwandlung und Auslesen in s | Gesamtzeit Export in s |
|---|---:|---|---:|---:|---:|
| Blacker Vespers | 4,9638 | 1080p | 4,4635 | 3,0411 | 8,1895 |
| Blacker Vespers | gleicher Take | 4K UHD | 16,3287 | 11,2882 | 17,2616 |
| The Architecture of Silence | 8,9658 | 1080p | 16,4051 | 15,3164 | 20,7753 |
| The Architecture of Silence | gleicher Take | 4K UHD | 59,4670 | 56,3495 | 60,3895 |

Die 1080p-Jobs hatten jeweils mehrere Sekunden Vorbereitungszeit. Für die Skalierung der reinen Bildarbeit sind daher die Zeiten der Bildschleife aussagekräftiger. Die Inhalte anderer Abschnitte können den Aufwand verändern.

Blacker Vespers lud 82 Module und 157 Kabel. Die Aufnahme umfasst 31 Signalspuren und den Zustand von 340 Parametern. The Architecture of Silence lud 97 Module und 206 Kabel mit 62 Signalspuren und 257 Parametern. Alle vier MP4-Dateien wurden vollständig dekodiert. Jede enthält 240 Zeitstempel im 24-fps-Raster, 239 Bildwechsel in der 320 × 180-Prüfvorschau und zehn Sekunden Stereo. Beide Auflösungen nutzen pro Stück denselben Take-Hash. Die dekodierten AAC-Spuren stimmen pro Stück sampleweise überein.
