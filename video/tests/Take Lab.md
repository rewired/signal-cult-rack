# Take Lab · Zehn Sekunden in Rack

Der Prototyp spielt einen festen Videoaufbau mit 24 Bildern pro Sekunde und 320 × 180 Pixeln ab. Für 10 Sekunden bei 48 kHz speichert er 480.000 Werte je Spur in einer 23.040.046 Byte großen Datei. Eine Auflösung oder ein Format Master im Live-Patch ändert dieses Testformat nicht.

## Ausprobieren

Im Video-Projekt startet `./tests/run_take.ps1 manual` eine eigene Testumgebung mit Rack 2.6.6, dem lokalen Testpatch und dem normalen Plugin-Build. Das Skript meldet den neuen Profilordner. Die reguläre Plugin-Installation bleibt unverändert. Spätere Starts erzeugen ein frisches Profil. Die vorherigen Takes bleiben in ihren jeweiligen Profilen erhalten.

1. Im Block **Transport** ist CAPTURE voreingestellt. RUN startet die Aufnahme. RST darunter bricht den Durchlauf ab und stellt die Anzeige auf Anfang. Ein vollständiger Take endet nach zehn Sekunden automatisch. Bei externer Musik zuerst TEST TONE ausschalten und L/R an die Audioeingänge anschließen. Ohne R wird L verdoppelt.
2. **Rings** liefert die Quelle, **Echo** verarbeitet das Bildgedächtnis. Während der Aufnahme Frequenz oder Mix bewegen. Die eingebauten Modulations- und Reset-Ausgänge steuern beide Module. **Take preview** zeigt das Ergebnis, **Stereo** gibt beide Kanäle über das in Audio 2 gewählte Gerät aus. Wähle im manuellen Test zuerst ein Gerät mit 48 kHz.
3. REPLAY wählt den letzten vollständigen Take. OPEN lädt eine gespeicherte Datei mit der Endung .sctake. RUN startet die Wiedergabe. Änderungen an Rings und Echo wirken sich dabei nicht mehr aus. CAPTURE schaltet zur Aufnahme zurück.
4. Über [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto) springt Umschalt+1 zum Transport neben dem Monitor und Umschalt+5 zum visuellen Block Echo. [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) liefert die Blocknamen. Der [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey) sitzt links neben Rings. Das Modul kann je nach Voreinstellung die eingebettete Palette ignorieren.

Der Patch benötigt zusätzlich VCV Core Audio 2 sowie den lokalen Signal-Cult-Video-Build mit Pattern, Feedback, Take Lab und Monitor. Take Lab ist nur im separaten Testbuild enthalten.

## Was der Vergleich misst

Die Aufnahme benutzt die echten Prozesswerte von Pattern und Feedback. Take Lab liest jede Spur an der passenden Sampleposition, rendert mit den vorhandenen Pattern- und Feedback-Shadern in eigenen Texturen und stellt diese Bilder am Videoausgang bereit. Die Wiedergabe füttert denselben Renderpfad aus der Datei. Bei langsamer Oberfläche werden ausstehende Bilder sequenziell berechnet. Der Monitor kann nur das jeweils letzte fertige Bild zeigen.

Der automatisierte Build bewegt den Frequenzparameter während der Aufnahme von 8 auf 17,25. Er protokolliert am Take-Lab-Ausgang RGBA16F vor der Anzeige und Float32-Stereo in Volt vor dem Audiointerface. Die Wiedergabe läuft in einem neuen Prozess ohne diese Parameteränderung. Der Test prüft jedes Byte, die drei Reset-Flanken, verschiedene Bilder und beide Tonspuren. Zwei Resets innerhalb desselben Bildintervalls bleiben in der Spur erhalten und leeren für das nächste Bild dieselbe Historie.

Die Übereinstimmung gilt für den Take-Lab-Ausgang. Der normale Live-Monitor ohne Take Lab kann einen anderen Bildtakt und eine andere Vorgeschichte haben. Aufnahme und Wiedergabe nutzen denselben spezialisierten Renderer. Der Vergleich prüft keine beliebigen Rack-Graphen, andere Grafiktreiber oder die analoge Ausgabe. Rückführung über SEND/RETURN, Masken, Bypass und andere Quellen werden abgewiesen. Der Test erfasst den internen Stereoton. Ein externer Mix wurde noch nicht separat vermessen.

## Wiederholen

Mit MinGW g++, MSYS2 Make, cygpath und Python ab 3.9 im Suchpfad und Rack SDK 2.6.6 beide Varianten bauen. Der Windows-Testhost erwartet die bestehende lokale Rack-Installation und die beiden Hilfsplugins im Benutzerprofil. Der Prüfer benötigt Python und NumPy.

```powershell
./tests/build_take.ps1 -Sdk $sdk -Test
./tests/build_take.ps1 -Sdk $sdk
python tests/take_patch.py
./tests/run_take.ps1 capture
$cap = Get-ChildItem build/qa-capture-* -Directory | Sort-Object CreationTime -Descending | Select-Object -First 1
$file = Get-ChildItem -LiteralPath $cap.FullName -Filter 'Take-*.sctake'
./tests/run_take.ps1 play $file.FullName
./tests/run_take.ps1 play $file.FullName -UiFps 6
$plays = Get-ChildItem build/qa-play-* -Directory | Sort-Object CreationTime -Descending | Select-Object -First 2
python tests/check_take.py $cap.FullName $plays[0].FullName $plays[1].FullName
```

Die QA-Dateien enthalten zusätzlich 110.592.000 Byte Rohbilder und 3.840.000 Byte Stereoton je Durchlauf. Der manuelle Build schreibt nur den Take. Im Prototyp liegen alle Spuren im RAM. Die Datei wird am Ende auf dem UI-Thread geschrieben. Lange Takes benötigen einen separaten Schreiber und einen begrenzten Puffer.

## Phase 3 · Offline-Export

Der Renderer öffnet einen unsichtbaren OpenGL-Kontext und benötigt keine laufende Rack-Sitzung, kein Audiogerät und keine Vorschau. Die Windows-Version nutzt libRack.dll aus der Rack-Installation, FFmpeg im Suchpfad und den HEVC-NVENC-Encoder. Aktuell unterstützt sie das zehnsekündige V1-Format für Pattern → Feedback. Sie berechnet Quelle und Feedback in der Ausgabeauflösung neu. Die Bildzeit ergibt sich allein aus dem Index des Frames. Auf die 240 Bilder folgen die Fertigstellung des Videostreams und das Einbetten des Stereotons mit 48 kHz. Die Skalierung entspricht 5 V für digitale Vollaussteuerung.

Im Projektordner mit MinGW g++ und Rack SDK 2.6.6 bauen. Für jeden Export einen freien Dateinamen wählen. Der Renderer überschreibt keine bestehende Ausgabe.

```powershell
./tools/build_renderer.ps1 -Sdk $sdk
$env:Path="D:/Program Files/VCV;$env:Path"
$take="build/qa-capture-65e88c0e/Take-1797582333903527000.sctake"
./build/take_render.exe $take verify build/qa-capture-65e88c0e/frames.rgba16f
./build/take_render.exe $take 1080p build/Export-HD.mp4
./build/take_render.exe $take 4k build/Export-UHD.mp4
python tests/check_export.py build/qa-capture-65e88c0e build/Export-HD.mp4 build/Export-UHD.mp4
```

Der optionale Modus `verify` und der Python-Test benötigen die Rohdaten des QA-Laufs. Für den normalen Export genügt die .sctake-Datei. Der Export ist eine Kommandozeilenfunktion. Die Rack-Oberfläche bleibt unverändert.

### Messung auf der GeForce RTX 2070

Alle Zeiten in Sekunden vom Start der Programmlogik bis zur fertig geschriebenen MP4, einschließlich Dateiprüfung, OpenGL-Initialisierung, Shader, GPU-Auslesen, FFmpeg, NVENC und Ton. Prozessstart durch Windows und anschließende Validierung sind ausgenommen. HEVC 4:4:4, 10 Bit, BT.709, NVENC P3, CQ 16, AAC Stereo, 24 fps. Die drei Durchläufe je Auflösung erfolgten nacheinander. HEVC 4:4:4 benötigt einen kompatiblen Player.

| Ausgabe | Lauf 1 | Lauf 2 | Lauf 3 | Median | Bilder/s inkl. Ton und Start |
|---|---:|---:|---:|---:|---:|
| 1920 × 1080 | 4,4543 | 4,4566 | 4,2833 | 4,4543 | 53,88 |
| 3840 × 2160 | 12,0703 | 12,2993 | 12,6667 | 12,2993 | 19,51 |

Im jeweils mittleren Lauf entfielen 1,6591 bzw. 6,2697 Sekunden auf Bilderzeugung, Umwandlung in YUV und synchrones Auslesen. Die Übergabe an FFmpeg dauerte 1,4708 bzw. 4,5854 Sekunden. Darin können Wartezeiten auf den Encoder stecken. Das Abschließen und Zusammenführen benötigte 0,9483 bzw. 1,0395 Sekunden. Die restliche Zeit entfiel auf Initialisierung und Vorbereitung. Das sind gemessene Zeiten im Programmablauf, keine isolierten GPU-Zeiten.

Alle drei MP4-Dateien pro Auflösung waren bytegleich. Die vollständige Dekodierung bestätigte jeweils 240 Bilder im Abstand von 1/24 Sekunde ohne identische Nachbarbilder und zehn Sekunden Stereo. Die beiden AAC-Kanäle korrelierten jeweils über 0,99999 mit dem Referenzsignal. In der ursprünglichen Auflösung stimmten alle 240 Rohbilder vor der Kodierung bitgenau mit der Rack-Aufnahme überein. Bei anderer Auflösung verändert sich die räumliche Abtastung der Feedback-Texturen. Dort ist keine Pixelgleichheit mit der 320 × 180-Vorschau zu erwarten.
