# Signal Cult für VCV Rack · Projektbeschreibung

[Signal Cult – Handbücher und Downloads](https://docs.signal-cult.works/) · [English](PROJECT.md) · [Repository](../README.md)

Signal Cult verbindet Musiksequencing, Klangbearbeitung, Bildsynthese und die Steuerung mehrerer Rechner in einem modularen Rack. So kann ein einziger Taktimpuls eine neue musikalische Phrase auslösen und gleichzeitig das Bühnenbild wechseln. Die Verbindung entsteht durch die Verkabelung im Patch. Wer nur Bilder erzeugen oder ausschließlich mit Ton arbeiten möchte, kann die Bereiche auch einzeln nutzen.

Das [Hauptmanifest](../plugin.json) führt **80 Module** in Signal Cult 2.2.1 für Audio (7), Video (69) und Link (4). Das [Patchport-Manifest](../patchport/plugin.json) enthält vier eigenständige Module für Patchport 2.0.42. Die Versionsnummern beziehen sich auf die Quellen. Prüfe vor dem Ausprobieren die installierte Version.

## 1. Wie die Bereiche zusammenspielen

| Bereich | Aufgabe | Beispiel für den Signalweg |
|---|---|---|
| [Audio](https://docs.signal-cult.works/audio/) · 7 Module | Sequenzen und Phrasen entwickeln, Klang formen | Drift liefert Tonhöhe und Gate an eine Synthesizerstimme. Ihr Audiosignal läuft über Filter Cult zu Audio 2. |
| [Video](https://docs.signal-cult.works/video/) · 69 Module | Bilder erzeugen, verfremden, mischen und aufzeichnen | Eine Vektorform wird vervielfältigt, eingefärbt und in Pixel umgewandelt. Monitor zeigt das Ergebnis, Recorder zeichnet die Performance auf. |
| [Link](https://docs.signal-cult.works/link/) · 4 Module | Polyphone Steuersignale zwischen Rack-Instanzen austauschen | Rechner A sendet Trigger. Rechner B empfängt sie und steuert damit seine eigenen Klänge oder Bilder. |
| [Patchport](https://docs.signal-cult.works/patchport/) · 4 Module | Optionaler VST3-Host für Windows | Noten und Parametersteuerung kommen aus Rack. Das Instrument liefert Stereo oder mehrere getrennte Audiobusse zurück. |

### Drei praktische Einstiege

**Ein Bild erzeugen.** Shape → Array → Vector Style → Vector Render → Monitor. In Shape einen Kreis wählen, in Array mehrere Kopien anordnen und in Vector Style die Füllung festlegen. Bis zum Renderer bleiben die Objekte einzeln bearbeitbar. Wer den Abstand ändern möchte, greift in Array ein. Wer das fertige Bild entfärben möchte, setzt Grade hinter Vector Render. Diese Unterscheidung erklärt, warum die Buchsen für Vektorszenen und Bilder verschiedene Signaltypen verwenden.

**Eine Szene im Takt wechseln.** Im [Scenes-Tutorial](scenes/TUTORIAL.md) öffnet Shift+1 den Blick auf RUN und RST, Shift+5 führt zu den Pads. Im Beispiel *Track to Picture* wechselt das Bild nach dem Start von Ringen zu Streifen. Bei *Picture to Track* bestimmt die Pad-Auswahl den Wechsel in Drift. Das dritte Beispiel blendet mit Blend+ die Streifen über zwei Schläge ein. Alle drei Übungen sind absichtlich stumm. Für genaue Taktgrenzen beide Module über dieselbe externe Clock und denselben Reset steuern.

**Eine Aufnahme vorbereiten.** In Format Master den Projektordner und die Bildformate festlegen. Das fertige Bild im Monitor kontrollieren und den gewünschten Signalweg für Recorder auswählen. Einen kurzen Take aufnehmen und offline rendern. Mit ffprobe Bildgröße, Bildrate, Laufzeit und vorhandene Tonspuren prüfen. Erst danach die lange Performance aufzeichnen. Der [MP4-Leitfaden](../video/docs/guides/mp4.html) beschreibt den Export.

### Bedienung und gemeinsames Design

Eingänge liegen in der Regel links, Ausgänge auf einer abgesetzten Fläche rechts. Die Mitte eines CV-Reglers vertikal ziehen, um den gespeicherten Grundwert zu verändern. Der Außenring bestimmt die Modulationstiefe **Influence** von −100 % bis +100 %. Negative Werte kehren die Wirkung um. Der Zeiger bleibt beim Grundwert. Mit angeschlossenem CV zeigt der Bogen den Modulationsbereich und der leuchtende Punkt den momentanen Wert.

Das [Shared Kit](../shared/kit/README.md) bündelt Bedienkonzept, grafische Bausteine, Markenassets und Handbuchvorlagen. Audio verwendet Türkis, Video Rot und Link Blau. Die Kabelfarben folgen unabhängig davon dem Signaltyp. Der [Katalog der Bedienelemente](../shared/kit/guidelines/PANEL-CONTROLS.md) beschreibt die gemeinsamen Komponenten.

## 2. Modulverzeichnis

Die Tabellen sind nach Einsatzgebiet sortiert. **Modul** ist der sichtbare Name, **ID im Patch** die gespeicherte Kennung. So findet man beispielsweise Theia Bridge in einer Patchdatei unter `Splice`. Die drei Plates haben eigene IDs. Für Score unterscheiden die [Studio-Dokumentation](score/P4.md) und die [Keynote-Beispiele](score/P7.md) zwischen erprobten Entwicklungsstufen und geplanten Funktionen.

### Audio · 7

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Drift** | `Drift` | Sequencer mit acht Spuren für Melodien und Rhythmen. Einzelne Schritte bearbeiten, Akkordfolgen festlegen, Frage und Antwort zwischen Spuren gestalten und Szenen verketten. |
| **Filter Cult** | `FilterCult` | Polyphones Stereofilter mit 81 Modellen, Modelllisten mit Tags und individuellen Übergängen pro Schritt. |
| **Filter Control** | `FilterControl` | 8 HP links neben Filter Cult. CV, STEP und RST steuern die Modellwahl. A–D modulieren die Modellparameter. |
| **Score** | `Score` | Phrasen aufnehmen und Noten und Rhythmen in Score Studio bearbeiten. |
| **Score In** | `ScoreIn` | Linke Erweiterung mit zwei polyphonen Noteneingängen, acht CV- und acht Gate-Eingängen. |
| **Score Out** | `ScoreOut` | Rechte Erweiterung mit vier polyphonen Notengruppen, acht CV- und acht Trigger-Ausgängen. |
| **Plate 4P** | `Plate4P` | Beschriftet eine Rack-Reihe auf 4 HP. Dient auch zur Auswahl und Navigation zwischen Reihen. |

### Video · Projekt, Vorschau und Austausch

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Format Master** | `FormatMaster` | Legt Projektordner, Vorschau, Ausgabeformat, Mediengröße und Clip-Takt fest. Ausgangspunkt für Aufnahme und Offline-Export. |
| **Monitor** | `Monitor` | Zeigt das Bild im richtigen Seitenverhältnis. Zum Vergleichen vor und nach einem Effekt anschließen. |
| **Recorder** | `Recorder` | Zeichnet eine Performance als Take auf und rendert sie mit den Einstellungen des Format Master offline. |
| **Video Send** | `VideoSend` | Teilt Livebilder über Spout unter Windows, Syphon unter macOS oder PipeWire unter Linux. |
| **Video Receive** | `VideoReceive` | Übernimmt den Bildstrom einer anderen Anwendung über die jeweilige Plattform-Schnittstelle. |
| **Theia Bridge** | `Splice` | Experimentelle RGB-Verbindung zu Theia. Output links und Source rechts anordnen. Mit Theia 2.0.0 und 2.1.0 getestet. |
| **Plate 8P** | `Plate8P` | Reihenbeschriftung auf 8 HP mit anpassbarer Videovorschau und Vollbildansicht. |

### Video · Quellen und Bildsynthese

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Pattern** | `Pattern` | Erzeugt Bildmuster auf der Grafikkarte. Eine einfache Quelle für den ersten Test von Effekten und Monitor. |
| **Color Source** | `ColorSource` | Erzeugt eine einfarbige 16-Bit-RGBA-Fläche. RGB, CIELAB, HSV oder HSL wählen und die Kanäle samt Alpha modulieren. |
| **Media** | `Media` | Spielt Videos, GIFs, Rasterbilder und SVGs ab. CV steuert die Wiedergabe. Ton steht in Stereo und mit bis zu acht polyphonen Kanälen bereit. |
| **Noise** | `Noise` | Erzeugt 21 Texturen, darunter Simplex, Curl und Gabor. Bewegung, Verformung und Kachelung erlauben nahtlose Schleifen. |
| **Coordinates** | `Coordinates` | Liefert kartesische, polare, logarithmische oder kaleidoskopische Koordinaten für weitere Bildoperationen. |
| **Field Oscillator** | `FieldOscillator` | Formt Wellen, Audio und Bild-Wavetables zu bewegten Feldern. Verstimmte Stimmen und getrennte RGB-Phasen erzeugen Farbmuster. |
| **Interference Field** | `InterferenceField` | Überlagert zwei Wellenfelder. Phasenverschiebung verändert das Interferenzbild. Ein eigener Ausgang liefert die Schwebung. |
| **Broken FM** | `BrokenFM` | Erzeugt räumliche Phasen- und Frequenzmodulation mit instabilem Träger, Rückkopplung und Nachleuchten. |
| **Vector Scope** | `VectorScope` | Zeichnet polyphone XYZ-Signale als räumliche Figuren mit Drehung und Leuchtspuren. Interne Oszillatoren liefern Testsignale. |
| **Reaction Diffusion** | `ReactionDiffusion` | Lässt aus einem Startbild Gray-Scott-Muster wachsen. Trigger setzen neue Impulse, Masken begrenzen das Wachstum und Vektoren lenken es. |

### Video · Masken, Abstände und Licht

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Key** | `Key` | Gewinnt aus der Helligkeit eine weiche Maske. Damit lassen sich helle Bildbereiche gezielt überblenden. |
| **Distance Transform** | `DistanceTransform` | Berechnet aus Helligkeit oder Alpha ein Distanzfeld, Kanten und Oberflächennormalen. |
| **Distance Field** | `DistanceField` | Formt und kombiniert 37 Grundformen. Der vorzeichenbehaftete Abstand zur Kontur erlaubt präzise Ränder und weiche Übergänge. |
| **SDF Boolean** | `SdfBoolean` | Verknüpft bis zu vier Distanzfelder. Formen lassen sich vereinigen, ausschneiden und gemeinsam transformieren. |
| **Flow Field** | `FlowField` | Erzeugt animierte Richtungsfelder oder leitet Bewegungsrichtungen aus Verläufen, Konturen und Winkelkarten ab. |
| **Islands** | `Islands` | Erkennt zusammenhängende Maskenflächen. Liefert je Fläche Kennung, Größe, Schwerpunkt, lokale Koordinaten, Farben und weitere Merkmale. |
| **Relief** | `Relief` | Beleuchtet Höhenkarten oder RGB-Normalen. Diffuse Anteile, Glanzlichter und Schattierung lassen sich getrennt weiterverarbeiten. |

### Video · Position und Wiederholung

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Transform** | `Transform` | Verschiebt, dreht, spiegelt oder vergrößert das gesamte Bild. |
| **Warp** | `Warp` | Verformt Pixel in zehn Modi über Vektorfelder und Konturen. Farbkanäle können unterschiedlich versetzt werden. |
| **Scatter** | `Scatter` | Wiederholt ein RGBA-Bild zwischen geordnetem Raster und Zufallsverteilung mit variabler Größe und Drehung. |
| **Tile Sampler** | `TileSampler` | Verteilt eine Quelle auf Kacheln. Steuerbilder bestimmen Größe, Drehung, Dichte, Farbe und Richtung pro Kachel. |

### Video · Mischen, Kanäle und Farbe

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Blend** | `Blend` | Überblendet zwei Bilder mit elf Mischmodi. CV regelt die Mischung, eine Helligkeitsmaske begrenzt sie räumlich. |
| **Blend+** | `BlendPlus` | Mischt acht RGBA-Ebenen mit zwei Gruppen, Einschleifwegen, Direktausgängen und CV für die Deckkraft. |
| **Split** | `ChannelSplit` | Zerlegt ein Bild in die Komponenten von RGB, CIELAB, HSV oder HSL sowie Alpha. |
| **Join** | `ChannelJoin` | Setzt getrennt bearbeitete Farbkomponenten und Alpha wieder zu einem Bild zusammen. |
| **Color Synth** | `ColorSynth` | Ordnet Video- oder RGBA-Signale einem Farbraum zu. Jeder Kanal lässt sich einzeln formen, Alpha separat ausgeben. |
| **Grade** | `Grade` | Korrigiert Farbton, Sättigung und Kontrast per CV. Kann das Bild entsättigen oder invertieren. |
| **Curves** | `Curves` | Bearbeitet RGB gemeinsam oder Rot, Grün, Blau und Alpha einzeln über Kurven. CV mischt das Ergebnis bei. |
| **Transfer Function** | `TransferFunction` | Formt RGB-Werte mit Übertragungsfunktionen, Kurven und Quantisierung. Das Histogramm zeigt die Verteilung der Ausgangswerte. |
| **Color Ramp** | `ColorRamp` | Ordnet Bildwerten Farbstützpunkte mit Alpha oder eine prozedurale Kosinuspalette zu. |
| **Video Quantizer** | `VideoQuantizer` | Reduziert RGB, Helligkeit oder einen Einzelkanal auf 2 bis 64 Stufen mit drei Ausgabebereichen. |

### Video · Filter, Zeit und Bildstörungen

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Filter** | `Filter` | Bietet Gauß-Weichzeichnung, Schärfung, Sobel-Kanten, Hochpass, Reliefprägung und Medianfilter. |
| **Fast Blur** | `FastBlur` | Verwischt mit variablem Radius, getrennten Achsen und Drehung. Eine Maske begrenzt den Effekt. |
| **Pixelate** | `Pixelate` | Zerlegt das Bild in quadratische oder rechteckige Blöcke. Das Raster lässt sich drehen und verschieben und berücksichtigt Transparenz. |
| **Composite** | `Composite` | Simuliert analoge PAL- und NTSC-Signale mit Farbverzögerung und Interferenzen. |
| **Feedback** | `Feedback` | Führt frühere Bilder gedreht und abgeschwächt zurück. Bewegungen hinterlassen abklingende Spuren. |
| **Time Field** | `TimeField` | Verwendet eine Zeitkarte für räumlich unterschiedliche Verzögerungen, Schlitzscan, RGB-Versatz, Standbild und Rückkopplung. |
| **Raster Rupture** | `RasterRupture` | Erzeugt gerichtete Rasterstörungen, Toner- und Kopierspuren mit neun unabhängigen Wegen für Bildmasken. |
| **Grid Rot** | `GridRot` | Lässt Zellen und bewegte Gruppen zerfallen. 13 räumliche und zeitliche Operationen erzeugen Brüche und sich ausbreitende Störungen. |
| **Bucket Rot** | `BucketRot` | Taktet Bilder durch 64 Verzögerungsstufen mit Paketfehlern, unabhängigen Wellen und Rückkopplung. |
| **CRT SIM** | `CrtSim` | Kombiniert getrennte Röhren- und Pixelstufen mit Leuchtstoffmasken und analogen Störungen. 26 Voreinstellungen dienen als Ausgangspunkt. |

### Video · Zwischen Bild und Spannung

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Video to Signal** | `VideoToSignal` | Tastet das Bild ab und liefert CV, Audio oder einen synchronisierten Pixelstrom. |
| **Signal to Video** | `SignalToVideo` | Wandelt CV und Audio in Graustufenbilder um oder rekonstruiert einen synchronen Pixelstrom. |

### Video · Vektorgrafik und Schrift

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Shape** | `VectorShape` | Erzeugt editierbare Formen wie Kreise, Polygone, Sterne, Linien und Bögen. |
| **Text** | `VectorText` | Formt Text zu einzelnen Zeichen, Wörtern, Zeilen oder ganzen Blöcken für die Vektorverarbeitung. |
| **Text Cue** | `TextCue` | Links an Text andocken. LRC-, SRT-Dateien oder Trigger steuern die Zeilen. TRIG, PROG und ACTV melden Verlauf und Aktivität. |
| **SVG** | `VectorSvg` | Lädt eingebettete SVG-Schlüsselbilder. CV interpoliert Geometrie, Füllungen und Konturen. |
| **Array** | `VectorArray` | Vervielfältigt eine Vektorszene auf einem Raster, entlang einer Linie oder auf einem Ring. |
| **Vector Merge** | `VectorMerge` | Legt bis zu vier Szenen in Zeichenreihenfolge übereinander. Jede Ebene hat ein Gate und bleibt über ein Attribut erkennbar. |
| **Vector Select** | `VectorSelect` | Wählt Objekte nach Bereich, Schritt, Zufall, Welle, Radius oder Bildmaske für die weitere Bearbeitung aus. |
| **Vector Transform** | `VectorTransform` | Verschiebt, dreht, skaliert und schert einzelne Objekte über CV und Attribute. |
| **Vector Style** | `VectorStyle` | Steuert Füllung, Deckkraft und Kontur pro Objekt über CV und Attribute. |
| **Vector Render** | `VectorRender` | Wandelt Objekte in Pixel um. Liefert RGBA, Abdeckungsmaske, Objektkennung und Distanz als getrennte Ausgaben. |

### Video · 3D und programmierbare Bilder

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Fractal** | `Fractal` | Erkundet zehn räumliche Fraktale mit CV-Kamera und sieben getrennten Renderausgaben. |
| **Distance Field 3D** | `DistanceField3D` | Verknüpft zwei räumliche Grundkörper über boolesche Operationen, weiche Übergänge und Extrusion. |
| **Mesh** | `Mesh` | Lädt statische und animierte GLB-Modelle mit Materialien, Skelettanimation und Morph-Zielen. Unterstützt CV-Wiedergabe und Rückkopplung um ein Bild. |
| **Mesh CV** | `MeshCV` | Rechts an Mesh andocken. Steuert unter anderem Clip, Modellteil, Morph-Ziele, Verformung, Eigenleuchten, Sichtfeld und Schnittlage. |
| **Shader Cult** | `ShaderCult` | Studio für eigene Shadertoy-kompatible GLSL-Effekte mit Buffer A, vier Bildkanälen, acht CV-Reglern, Live-Nachladen sowie CV- und Stereoausgabe. |
| **Shader Cult CV** | `ShaderCultCV` | Bis zu vier Erweiterungen ergänzen jeweils acht CV-Eingänge und acht geglättete Ausgänge für Shader. |

### Video · Szenenwechsel

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Scenes** | `Scenes` | Speichert Reglerstellungen über mehrere Videomodule auf acht Pads. Ruft sie sofort, überblendet oder taktsynchron ab und kann Drift per Szenen-CV steuern. |
| **Scenes + 8** | `ScenesPlus` | Erweitert Scenes rechts um acht weitere Pads. Mehrere Erweiterungen lassen sich kombinieren. |
| **Scenes + 16** | `ScenesPlus16` | Ergänzt rechts 16 Pads mit eigenen polyphonen Gates. Mit weiteren Scenes-Erweiterungen kombinierbar. |

### Link · 4

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Session** | `Session` | Verbindet Rack-Instanzen in einer verschlüsselten Sitzung. Tempo und Transport können gemeinsam genutzt werden. |
| **Send** | `Send` | Sendet Steuerspannungen, Tonhöhen, Gates oder Trigger mit bis zu 16 Stimmen je Eingang. |
| **Receive** | `Receive` | Ordnet acht polyphone Empfangswege entfernten Send-Bänken zu. Die Wege lassen sich einzeln stummschalten. |
| **Plate 2P** | `Plate2P` | Schmaler Abstandhalter mit 2 HP und einstellbarer Akzentlinie. |

### Patchport · 4

| Modul | ID im Patch | Aufgabe und Einsatz |
|---|---|---|
| **Patchport** | `PluginHost` | Lädt ein VST3-Instrument oder einen Effekt in einem separaten Prozess. Verarbeitet Stereo und polyphone Notensteuerung per CV. |
| **Patchport CV In** | `CVSidecar` | Ergänzt acht CV-Eingänge, um Parameter des geladenen Plugins aus dem Rack zu steuern. |
| **Patchport Audio Out** | `AudioOut` | Führt zusätzliche Audiobusse des Plugins über acht frei zuweisbare Stereopaare ins Rack. |
| **Patchport Trigger Notes** | `TriggerNotes` | Wandelt polyphone Trigger in Noten pro Kanal und polyphone Gates um. |

## 3. Werkzeuge für die tägliche Arbeit

Alle Pfade beziehen sich auf das Repository `signal-cult-rack/`, sofern kein anderer Ausgangspunkt genannt ist. Der Schwerpunkt liegt auf Werkzeugen für Inhalte, Patches, Tests und Auslieferung. Die native Übersetzung der Plugins ist ausgeklammert.

### Musik, Patches und Netzwerk

| Werkzeug | Wofür es eingesetzt wird |
|---|---|
| [drift_midi.py](../audio/tools/drift_midi.py) | Tauscht einen viertaktigen Block gespeicherter Drift-Schritte mit einer Standard-MIDI-Datei aus. Der Export erfasst die eingetragenen Schritte. Live-Modulationen bleiben außen vor. Der Import schreibt eine neue Rack-JSON-Datei. Abhängigkeiten sind mido und zstandard. |
| [arrangements.py](../audio/tools/arrangements.py) | Rekonstruiert drei historische Performance-Patches mit der Verkabelung von Velvet Relay. Für ältere Materialien zuerst die Plugin-IDs prüfen. |
| [Score-Werkzeuge](../audio/tools/) | `score_demo.py` erstellt eine Laborumgebung, `score_drift.py` einen gestoppten Vergleichspatch, `score_ensemble.py` ein audiovisuelles Ensemble und `score_keynote.py` mehrere über ein Keyboard gesteuerte Stimmen. Die [Score-Übersicht](score/README.md) erläutert die Versuche. |
| [Scenes-Generator](scenes/generate.py) | Erstellt die drei Lehrpatches zu Drift, Scenes und Blend+. Die [Testanleitung](scenes/TESTS.md) erklärt unter anderem die Verzögerung um ein Sample, wenn Drift den Takt liefert. |
| [LAN16](../link/patches/LAN16/) | `generate.py` erzeugt die Netzwerkbeispiele. `package.py` fasst die öffentlichen Dateien und Hinweise für die Weitergabe zusammen. |
| [Link Desktop Bridge](../link/internet/README.md) | Im privaten LAN genügen die Rack-Module. Für Internetverbindungen läuft die optionale Bridge auf beiden Rechnern neben Rack. Sie unterstützt WebRTC und direktes TCP. Übertragen werden Steuersignale. Audio, Video und die Taktsynchronisation von Ableton Link laufen außerhalb dieser Verbindung. |

### Bild, Aufnahme und Qualitätskontrolle

| Werkzeug | Ergebnis oder Prüffrage |
|---|---|
| [Video-Werkzeuge](../video/tools/) | `sigil.cjs` erzeugt das 3D-Modell `sigil.glb`. `mesh_preview.cjs` prüft die Darstellung mit dem Modell und den Shadern aus Rack. `stage.py` stellt lokal einen Stand der Quellen zusammen. |
| [Renderer-Prüfungen](../video/tools/Renderers.md) | `render_graph.ps1` unterstützt lokale Renderdurchläufe. Ein Graph beschreibt die Verbindungen und Verarbeitungsschritte. Ein Take hält eine Performance für die spätere Wiedergabe fest. Ein Export ist die daraus erzeugte Mediendatei. |
| [Video-Tests](../video/tests/) | `check_graph.py`, `check_take.py` und `check_recorder_take.py` prüfen die Zwischenstufen. `check_audio.py` und `check_export.py` untersuchen Ton und Ausgabe. Weitere Tests behandeln SVG, Vektoren, Mesh, Shader, Kacheln, Spout und Leistung. |
| FFmpeg und ffprobe | FFmpeg verarbeitet Medien. ffprobe liest technische Eigenschaften aus. Bei einem zeitlichen Versatz zunächst Anfang, Dauer und Bildrate prüfen und anschließend die betroffene Stelle mit dem Take vergleichen. |
| [Link-Tests](../link/tests/) | Prüfen das Zusammenspiel mehrerer Prozesse und die Überwachung des Transports. Die Desktop Bridge besitzt zusätzliche Tests für ihre Oberfläche. |
| [Projektwerkzeuge](../tools/) | `check_panel_controls.py` kontrolliert den Bestand der Bedienelemente. `shared/kit/check_licenses.py` prüft Lizenzen. `verify.py` und `tools/compare_packages.py` helfen bei der Prüfung und dem Vergleich entpackter Pakete. |

### Wie aus einem Patch ein verteilbares Beispiel wird

1. **Orientierung schaffen.** Genau einen Inklen Cable Colour Key ganz links in die erste Reihe setzen und 1 HP Abstand lassen. Stoermelder GLUE benennt Aufgaben wie „Cyan fill“ oder „Kick decay“. Die Beschriftungen müssen Titel, Logo, Buchsen und Bedienfelder frei lassen.
2. **Navigation festlegen.** Stoermelder GOTO führt mit Shift+1 zu Monitor und Transport. Sofern vorhanden, liegen Drum-Sequencer, Stimmen, Drum-Bus und visuelle Partitur auf Shift+2 bis Shift+5. Weitere Ziele nur bei Bedarf vergeben und im Tutorial aufführen.
3. **Transport speichern.** RUN ausschalten, zum Anfang zurücksetzen und RST loslassen. Alle Drift-Instanzen müssen gestoppt sein. Bei Patches mit Stereoausgabe Audio 2 auf Kanal 1 und 2 verkabeln. Die öffentliche Kopie bleibt ohne ausgewähltes Audiogerät. Die persönliche Kopie behält ihre eigene Hardwarekonfiguration.
4. **Daten erhalten.** PackOne erwartet Dezimalzahlen etwa für Breite, Position und Zoom. Aus `15.0` darf hier beim Export kein `15` werden. [rack_json.js](../shared/kit/docs/rack_json.js) und [composition_patch.py](../shared/kit/docs/composition_patch.py) helfen beim Umgang mit Rack-Dateien und Browserdownloads.
5. **Den tatsächlichen Download öffnen.** In Rack fehlende Module, Beschriftungen, Sprungziele und Startzustand kontrollieren. Ein Druck auf RUN muss vom Anfang starten. Bei älteren Betaversionen Originale sichern und inkompatible Patches in neuen Dateien aufbauen.

| Taste | Farbe | Signal |
|---|---|---|
| 1 | Rot `#f3374b` | Audio und Rasterdaten in Audiorate |
| 2 | Gelb `#ffb437` | Tonhöhe in V/Oktave |
| 3 | Grün `#00b56e` | Sonstige Steuerspannungen |
| 4 | Blau `#3695ef` | Clock, Gate, Trigger, RUN und Reset |
| 5 | Magenta `#e548d0` | Bild, Koordinaten und Videorückkopplung |
| 6 | Anthrazit `#343438` | Masken und Silhouetten |
| 7 | Orange `#ff8126` | Vorzeichenbehaftete Distanzfelder |
| 8 | Hellgrau `#d1d1d5` | Einzelne Farbkanäle und Alpha |
| 9 | Türkis `#24d9dc` | Vektorszenen mit Geometrie und Attributen |

## 4. Wie die visuellen Handbücher entstehen

Die Redaktion pflegt Kapitel, Abbildungen, interaktive Beispiele und Patchdateien als Quellen. Ein gemeinsamer Generator erstellt daraus die Website und eigenständige HTML-Dateien. Eine beschriftete Abbildung und ihr Erklärungstext gehören dadurch in beiden Ausgaben zum selben Kapitel.

### Schritt 1 · Die richtige Quelldatei finden

| Bereich | Einstieg für die Redaktion | Offline-Ausgabe |
|---|---|---|
| Drift | [manual.json](../audio/docs/drift/manual.json) und [Melody Lab](../audio/docs/drift/lab.js) | `audio/Drift.html` |
| Score | [manual.json](../audio/docs/score/manual.json) | `audio/Score.html` |
| Filter Cult | [manual.json](../audio/docs/filtercult/manual.json) und [Paneldarstellung](../audio/docs/filtercult/panel.js) | `audio/FilterCult.html` |
| Video | [manual.json](../video/docs/manual.json), [Vorbereitung](../video/docs/prepare.py) und [Leitfäden](../video/docs/guides/) | `video/Signal Cult - Visual Manual.html` |
| Link | [manual.json](../link/docs/manual.json) und [Vorbereitung](../link/docs/prepare.py) | `link/Signal Cult Link.html` |
| Patchport | [manual.json](../patchport/docs/manual.json) und [Interaktionen](../patchport/docs/hooks.js) | `patchport/Patchport.html` |

Plate 4P hat seinen Platz auf der [Audio-Übersicht](https://docs.signal-cult.works/audio/#plate). Für Score liegen zusätzliche [Entwicklungsunterlagen](score/PLAN.md) vor. Die drei Audio-Handbücher gehören offline in denselben Ordner, damit die gegenseitigen Verweise funktionieren.

### Schritt 2 · Ein Kapitel schreiben oder ändern

Zuerst die englische Fassung bearbeiten, dann die Übersetzung. In `manual.json` die Liste `pages` prüfen. Die stabile `id` identifiziert das Kapitel für Direktlinks. `name` benennt den Eintrag in der Navigation. `bodyFile` kann auf eine eigene Inhaltsdatei zeigen.

Ein konkretes Beispiel aus dem Video-Handbuch ist der Eintrag für den Export.

```json
{"id": "mp4", "name": "From performance to MP4", "bodyFile": "guides/mp4.html"}
```

Wer die Exportanleitung korrigiert, bearbeitet [guides/mp4.html](../video/docs/guides/mp4.html). Die ID bleibt gleich, damit vorhandene Links weiterhin ankommen. Bei automatisch ergänzten Kapiteln auch die in `prepareContent` benannte Vorbereitung prüfen. Die kurze Liste in der Video-Konfiguration enthält nur einen Teil des fertigen Handbuchs.

Ein Modulkapitel beginnt mit dem praktischen Zweck. Danach folgen Ein- und Ausgänge, Signalarten, Wertebereiche, Einheiten, Bedienelemente und Zustände. Zum Abschluss erhält der Leser eine kurze Aufgabe mit beobachtbarem Ergebnis. Für Key wäre eine passende Übung, ein kontrastreiches Bild anzuschließen und den Schwellenwert zu verschieben. Im Monitor muss sich die helle Fläche der Maske verändern.

### Schritt 3 · Panels, Marker und Medien vorbereiten

- Einzelne Panels in Rack in Light und Dark aufnehmen. Kabel dürfen keine Bedienelemente verdecken. Eine verkabelte Gesamtansicht dient separat der Orientierung.
- Nummerierte Marker mit den passenden Textabschnitten verbinden. Klicks müssen in beide Richtungen funktionieren. Bei Themenwechsel, Vergrößerung und schmalem Bildschirm muss jeder Marker am richtigen Regler bleiben.
- Link unterstützt Aufnahmen mit [capture.ps1](../link/docs/capture.ps1). Für SVG-Panels und die Tour gibt es [panel_svg.py](../shared/kit/docs/panel_svg.py) und die [Tour-Werkzeuge](../shared/kit/docs/tour_panels/).
- Video hält PNG, WebP und WebM einzeln über Git LFS in `video/docs/captures/`. Vor dem Erzeugen die echten Mediendateien laden. [render_guides.py](../video/docs/render_guides.py) aktualisiert Standbilder und stumme Clips mit ModernGL, Pillow und FFmpeg.

### Schritt 4 · Inhalte und Interaktionen zusammenführen

Die Vorbereitung ergänzt Kapitel, Daten und Beispiele. Bei Video hilft `navigation.py` mit der Navigation in Beispielpatches. Produktspezifische Interaktionen liegen in `hooks.js` und werden über `window.SCManual.registerPageHook` eingebunden. Das Melody Lab ist ein Beispiel für ein interaktives Werkzeug innerhalb des Handbuchs.

[build_manual.py](../shared/kit/docs/build_manual.py) führt Inhalte und Medien mit `shell.in.html`, `manual.css` und `manual.js` zusammen. Hier liegen die gemeinsamen Funktionen für Suche, Navigation, Darstellung und Vergrößerung. Audio und Video besitzen eigene Aufrufskripte für ihre zusätzlichen Arbeitsschritte. Der [Vorlagenleitfaden](../shared/kit/guidelines/DOCS-TEMPLATE-GUIDE.md) beschreibt die Schnittstellen.

**Online** liegen HTML und Medien getrennt im jeweiligen Verzeichnis `_site/`. **Offline** sind die benötigten Medien in der HTML-Datei eingebettet. Für kompakte Ausgaben kann der gemeinsame Generator geeignete Medien mit `--compact` verkleinern. Änderungen immer in den Quellen vornehmen, da der nächste Lauf erzeugte Dateien ersetzen kann.

### Schritt 5 · Lokal erzeugen und prüfen

Ausgangspunkt ist PowerShell im Ordner `signal-cult-rack/`. Verwendet werden Python ab 3.10, Pillow, Node.js ab 20, Playwright mit Chromium und Git LFS. Weitere Voraussetzungen für Medien und die Gesamtwebsite stehen im [Pages-Leitfaden](../tools/PAGES.md). Die Befehle sind eine Arbeitsanleitung und aktualisieren lokale Ausgaben.

```powershell
$env:NODE_PATH = (Resolve-Path ../tools/browser-testing/node_modules).Path
git lfs pull
python tools/local_manuals.py --check video
```

Das Beispiel erzeugt und prüft beide Video-Ausgaben. Für andere Aufgaben jeweils den passenden Aufruf wählen.

| Befehl | Umfang |
|---|---|
| `python tools/local_manuals.py --web-only audio` | Nur Audio für die Website erzeugen |
| `python tools/local_manuals.py --offline-only link` | Nur die lokale Link-Datei erstellen |
| `python tools/local_manuals.py --check` | Alle Bereiche lokal erzeugen und die vorgesehenen Prüfungen ausführen |
| `python tools/local_manuals.py --check --full` | Zusätzlich jeden Marker in allen geprüften Ansichten und Ausgaben anklicken |

[local_manuals.py](../tools/local_manuals.py) koordiniert die Aufrufe. `--check` benötigt beide Ausgabeformen. Der gemeinsame [Browserprüfer](../shared/kit/docs/check_manual.cjs) wird durch produktspezifische Tests ergänzt. Bei 390 und 1440 Pixeln auf abgeschnittene Texte, fehlerhafte Medien und Marker achten. Suche, Themenwechsel, Zoom und Rücklinks ausprobieren. Die Offline-Datei ohne Netzwerk öffnen und die heruntergeladenen Patches in Rack testen.

## 5. Website, 3D-Tour und Veröffentlichung

### Startseite

[products.json](../shared/kit/docs/products.json) enthält Produktnamen, Farben, Links und Kurzbeschreibungen. [build_site.py](../shared/build_site.py) kombiniert diese Daten mit `index.in.html`, `site.base.css` und `kit/docs/tokens.css`. Im Verzeichnis `shared/` erzeugt `python build_site.py --combined --site _site --sync-root` die kombinierte Startseite und gleicht die lokalen Stammdateien ab.

Die [3D-Tour](../shared/README.md) hat eigene Werkzeuge. `tour/build.cjs` bündelt den Viewer, `tour/generate-patina.cjs` erzeugt mit ImageMagick die Oberflächentexturen und `tour/check.cjs` prüft die Tour im Browser. Bei reduzierter Bewegung oder fehlendem WebGL stehen statische Kapitel bereit. Die [gemeinsamen Website-Bausteine](../shared/kit/website/README.md) regeln Navigation und Downloads.

### Vorschau der gesamten Website

**Wichtig bei der Fehlersuche** ist die Wahl des Quellstands. Die Handbuchprüfung liest die aktuellen Arbeitsdateien. Der Pages-Aufruf verwendet standardmäßig den letzten lokalen Commit. Eine eben geänderte Anleitung kann deshalb im Handbuchtest bereits stimmen und in der Gesamtvorschau noch fehlen.

Sobald die gewünschten Änderungen in Git gespeichert sind, lässt sich die Gesamtprüfung im Repository-Stamm starten.

```powershell
python tools/pages.py build
python tools/pages.py check
python tools/pages.py publish --dry-run
python tools/pages.py preview
```

Die [lokale Vorschau](http://127.0.0.1:8765/) bleibt auf ihrem gestarteten Stand. Nach einem neuen Durchlauf den Server mit Strg+C beenden und neu starten. Sprachwahl, Kapitelanker, Downloads und Rückwege zur Startseite prüfen. `tools/check_pages.cjs` und `tools/check_delivery.cjs` unterstützen die Prüfung der Seiten und Weiterleitungen.

Der Probelauf veröffentlicht nichts. Erst nach Freigabe gelangen die geprüften statischen Dateien mit `CNAME` und `.nojekyll` auf den Zweig `published-site`. Die alte GitHub-Pages-Adresse muss Anfragen einschließlich Sprache und Kapitelsprung weiterleiten. Die großen Offline-Handbücher gehören in die Downloadpakete.

### Was im Download steckt

Audio, Video und Link teilen sich ein Plugin. Die jeweiligen Beispielarchive enthalten die passenden Handbücher und das Farb-Preset `signal cult.vcvm`. Vor der Freigabe Archive entpacken, Inhalte und Prüfsummen vergleichen und die lokalen Links testen. Die Einreichung bei der VCV Library ist ein eigener Vorgang. Patchport hat [eigene Downloads](https://docs.signal-cult.works/patchport/download/) und benötigt die zu seiner Version passende `vst-worker.exe`.

## 6. Lokale Produktion außerhalb des Repositorys

Die folgenden Pfade beginnen im übergeordneten Arbeitsbereich. Sie gehören zur lokalen Produktion und sind für die Nutzung des Plugins nicht erforderlich.

| Pfad | Aufgabe |
|---|---|
| `tools/browser-testing/` und `tools/landing-build/` | Getrennte Browserabhängigkeiten für Tests und für die Erzeugung der 3D-Tour |
| `tools/rack-layout-exporter/` | Panel-Layouts exportieren und Ebenen für die visuelle Kontrolle aufbereiten |
| `production/signal-cult-3d/viewer/` | Eigenständige, dreh- und zoombare Rack-Demos. Vom Arbeitsbereich aus mit `python production/signal-cult-3d/viewer/serve.py` starten. |
| `production/Masters/` | Fertige Videoexporte und Audiomischungen für die weitere Produktion |
| `production/yt-material/` | Kanalgrafiken, Vorlagen und Begleittexte. `thumbnail.cjs` erzeugt mit Node.js, FFmpeg und ImageMagick ein Titelbild aus einem Frame des Masters. |

Für Kapitelmarken und Abspann zählt der endgültige Export aus DaVinci Resolve. Intro, Performance und Abspann können sich gegenüber der Rack-Aufnahme verschieben. Deshalb den ersten Schlag, die sichtbaren Wechsel und das Ende am fertigen Film prüfen. Persönliche Quelldateien, Produktionspatches und gerätespezifische Einstellungen bleiben von den öffentlichen Beispielen getrennt.
