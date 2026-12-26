# Signal Cult Video für VCV Rack

[Signal Cult · Alle Handbücher und Downloads](https://rewired.github.io/signal-cult-rack/) · [Zurück zur Übersicht](README.de.md) · [Interaktives Handbuch](https://rewired.github.io/signal-cult-rack/video/)

## Handbuch und Patches

Öffne das passende Kapitel per Rechtsklick auf das Modul und **Manual** oder mit **Strg+F1** über dem Modul.

Das englische Handbuch und die Beispielpatches werden mit `python -X utf8 docs/build.py` erzeugt. Öffne anschließend **Signal Cult - Visual Manual.html** oder entpacke **Signal Cult - Example Patches.zip**. Der Build gibt die aktuelle Anzahl der Module und Patches aus.

Die HTML-Datei lässt sich lokal im Browser öffnen. Jedes Modulkapitel enthält auch den passenden Einzelpatch. Für Media wählst du eine eigene Datei aus.

Ein modularer Videosynth für VCV Rack 2. Die Buchsen mit farbigem Ring verbinden die GPU-Texturen und Vektorszenen der Signal-Cult-Module. CV-Buchsen nehmen die normalen Spannungen aus Rack an.

Videoein- und -ausgänge haben einen Ring in der Grundfarbe des Signaltyps: Magenta für Bilder, Anthrazit für Masken und Keys, Orange für Distanzfelder, Hellgrau für Farbkanäle und Alpha sowie Türkis für Vektorszenen. Bei Ausgängen ist der Ring breiter und auch ohne Kabel bleibt die Signalfarbe sichtbar. Die Stecker-LED leuchtet bei vollständig verbundenem Kabel konstant in dessen Grundfarbe. Ein Video-Patchkabel verbindet zwei Signal-Cult-Videobuchsen, die auf dieselbe GPU-Textur zugreifen. Signal Cult prüft beim Einstecken an seinen Buchsen, ob die Gegenseite zum Signaltyp passt. Videoausgänge geben keine Steuerspannung aus.

Mit aktivierten Rack-Tooltips erscheint beim Verweilen auf einem Videoausgang eine Live-Miniatur oberhalb des Mauszeigers. Sie zeigt das Bild und seine Pixelgröße. Über einem VEC-Ein- oder -Ausgang siehst du die Geometrie in neutraler Farbe und die Anzahl der Elemente. Die Miniatur behält das Seitenverhältnis des Projekts bei. Bei **No VEC scene** prüfe die Verbindung zur Quelle. Für die endgültigen Farben verbinde den VIDEO-Ausgang von Vector Render mit Monitor.

**Patches aus 2.1.3** behalten die bisherigen Influence-Werte für Shape und Vector Render. Bei Shape bleibt die CV-Auswahl für Circle, Rectangle und Triangle auf diese drei Formen begrenzt. Wähle Polygon oder eine der weiteren Formen für den vollen CV-Bereich. Neu eingesetzte Shape-Module nutzen von Anfang an alle zehn Formen. Vector Render behält im alten Patch die VEC-Verbindung und die Breite von 12 HP. ID und DIST liegen über VIDEO und MASK. Neu eingesetzte Module sind 16 HP breit. Die Anordnung bleibt beim Speichern und erneuten Laden erhalten.

## Erster Patch

Öffne [Rings.vcv](Rings.vcv) in Rack. Ein **Pattern** erzeugt Ringe, ein zweites liefert eine Maske für **Warp**. **Feedback** mischt das vorige Bild gedreht und gezoomt wieder ein. **Monitor** zeigt das Bild mit korrektem Seitenverhältnis. Für einen kleineren Patch genügt **Pattern → Monitor**.

Mit **Fullscreen** zeigt der Monitor das laufende Bild bildschirmfüllend im korrekten Seitenverhältnis. Escape oder ein Klick bringt dich zurück zum Patch.

**Window 1:1** öffnet die rahmenlose Vorschau. Ziehe an einer Kante oder Ecke, um die Größe zu ändern. Seitenverhältnis und Aufnahmeauflösung bleiben erhalten. Am oberen Rand erscheint die Leiste zum Verschieben, Minimieren und Schließen. Der rote Pin hält die Vorschau standardmäßig über anderen Anwendungen. Ein Klick schaltet ihn um. Öffne bei laufendem Bewegtbild den Modulbrowser von Rack. Die angeheftete Vorschau sollte weiterlaufen, auch wenn der Mauszeiger außerhalb der Titelleiste bleibt. **1:1** stellt die Pixelgröße des Format Masters oder ohne Master die des Eingangssignals wieder her. Ein Doppelklick ins Bild wechselt auf dem aktuellen Bildschirm ins Vollbild und zurück. Escape verlässt zuerst das Vollbild und schließt anschließend das Fenster. Jeder Monitor speichert Position, Größe und Pin-Status im Patch.

**Pattern** bietet auf 10 HP Ringe, Streifen und ein Gitter. Der Pattern-Regler rastet beim Ziehen ein und schaltet beim Klicken zur nächsten Form. Mit Speed steht das Muster bei 0 Hz still. **Warp** bietet zehn Verzerrungen. Directional verschiebt das Bild entlang eines Winkels. Vector und Flow verwenden MAP X und MAP Y. Radial, Twist, Lens und Ripple funktionieren auch ohne Map. **Feedback** mischt das Eingangssignal mit dem vorherigen Bild. Unter ZOOM stehen die elf Mischmodi von Blend zur Wahl. Über SEND und RTN lässt sich ein Effekt in die Schleife einschleifen. MASK gewichtet den Mix mit Helligkeit und Alpha. Weiß lässt den eingestellten Mix durch, Schwarz und transparente Bereiche zeigen das aktuelle Eingangssignal. Verbinde zum Beispiel KEY von Distance Field mit MASK und stelle über SOFT die Übergangsbreite ein. Ohne Maskenkabel gilt der Mix für das ganze Bild. Rotation, Zoom und Abklingen werden nach verstrichener Zeit berechnet. Die angezeigten Einstellungen beziehen sich auf einen Referenztakt von 60 Bildern pro Sekunde.

In [Color Mask.vcv](Color%20Mask.vcv) erscheint ein zweites Muster nur in den helleren Bereichen des ersten. Beide Muster bewegen sich unabhängig.

- **Blend** mischt A und B mit einem CV-steuerbaren Mix-Fader und den elf Modi von Blend+. **Normal** überblendet A und B. Bei den übrigen Modi blendet der Fader das jeweilige Blendergebnis ein. Schwarz an **MASK** hält A, Weiß lässt die Mischung entsprechend dem Fader durch. Die Auflösung folgt A und bei allein angeschlossenem B dessen Bildgröße.
- **Key** erzeugt aus der Bildhelligkeit eine Maske. Level stellt den Schwellenwert ein, Soft die Breite des Übergangs. Invert kehrt die Maske um.
- **Transform** dreht, zoomt und verschiebt das Bild. **Mirror X** spiegelt links/rechts, **Mirror Y** oben/unten. Beide lassen sich unabhängig schalten und per CV steuern. Die Spiegelachsen folgen der Drehung des Bilds. Freigelegte Bereiche werden transparent.
- **Grade** bietet Schwarzweiß, Farbton, Sättigung, Kontrast und Invertierung mit je einem CV-Eingang. Der Alphakanal bleibt erhalten.

In [Folded Coordinates.vcv](Folded%20Coordinates.vcv) formt **Transfer Function** einen horizontalen Verlauf zu Streifen. **Coordinates** liefert außerdem vertikale, radiale und Winkelverläufe. Position, Drehung und Skalierung haben CV-Eingänge. Das Formatmenü bietet dieselben Presets und freien Pixelmaße wie Pattern. **Transfer Function** verarbeitet auch Farbbilder kanalweise und erhält Alpha. Neben Fold gibt es Sine Fold, Wrap und Steps mit CV für Amount, Bias und Mix.

## 3D und Fast Blur

Fractal bietet zehn Fraktaltypen. Distance Field 3D kombiniert zwei von fünfzehn Grundformen. Beide Module liefern OUT, DEPTH, NORM, MASK, ORBIT, ITER und AO aus demselben Renderdurchgang. Die Qualitätsstufe Live halbiert die interne Breite und Höhe. Das Ausgangsbild behält die Projektgröße. Fast Blur bietet fünf CV-Regler und einen Maskeneingang. Die neuen Module erfordern einen Build aus diesem Quellstand.

## Blend+

**PREVIEW** schaltet die elf Vorschaubilder in der Kopfzeile gemeinsam ein oder aus. Mit aktivierten Rack-Tooltips erscheint beim Verweilen über einem Vorschaubild eine größere Live-Ansicht mit Auflösung. Die Layer zeigen das Bild nach dem Insert und vor Maske, Mute und Fader. Gruppen und Master zeigen das jeweilige Ausgangsbild. Die Vorschau aktualisiert sich mit bis zu 12 Bildern pro Sekunde und ist anfangs ausgeschaltet.

**Blend+** mischt acht Videolayer, von Layer 1 im Hintergrund bis Layer 8 im Vordergrund. Pro Layer gibt es einen Opacity-Fader mit CV, elf Blend-Modi, einen Luminanzmasken-Eingang sowie **M** für Mute und **S** für Solo. Aktive Mute-Tasten leuchten rot, aktive Solo-Tasten gelb. Mehrere Solo-Layer lassen sich gemeinsam anzeigen. Der Master regelt die Deckkraft des gesamten RGBA-Bildes.

Die Tasten **MSTR**, **A** und **B** unter jedem Layer-Fader weisen ihn direkt dem Master oder einer Gruppe zu. Beide Gruppen haben eigene Opacity-Fader mit CV, **M** für Mute, **S** für Solo und Videoausgänge. **MSTR** mischt die Gruppe in den Master. Gruppen-Solo schaltet die gesamte Gruppe für den Solo-Mix frei. Im Master liegen **CHAIN**, **Group A**, **Group B** und die direkt auf **MSTR** gelegten Layer in dieser Reihenfolge übereinander. Die schmale Modusanzeige öffnet per Klick die Blend-Modi.

Für einen Insert patche **SEND → Effekt → RTN** am selben Layer oder an derselben Gruppe. Der Layer-Insert sitzt vor Maske und Fader, der Gruppen-Insert zwischen Gruppenmischung und Gruppenfader. Ohne Return-Kabel läuft das trockene Signal durch. Sobald ein Layer einer Gruppe mit Return im Solo-Modus aktiv ist, zeigt der Master die bearbeitete Gruppe als Einheit.

Links stehen die Spalten **IN** und **MASK** für die acht Layer. Rechts geben **D1–D8** die Layer einzeln mit Fader, Maske und Mute in der Quellauflösung aus. Darunter liegen die Gruppen- und Master-Ausgänge. Solo filtert nur den Master-Mix. **CHAIN** übernimmt ein Hintergrundbild oder den Ausgang eines weiteren Blend+ und setzt dabei die Bildgröße des Masters. Ohne **CHAIN** legt die erste sichtbare Quelle die Bildgröße fest. Andere Seitenverhältnisse bleiben mit transparenten Rändern erhalten. [Beispielpatch](Blend%20Plus.vcv)

## Curves und Color Ramp

**Curves** bearbeitet Tonwerte mit einer gemeinsamen RGB-Kurve und separaten Kurven für Rot, Grün, Blau und Alpha. Die RGB-Kurve läuft vor den drei Einzelkurven. Klicke ins Raster, um einen Punkt hinzuzufügen, ziehe ihn zum Bearbeiten oder entferne innere Punkte per Rechtsklick. Die glatte Interpolation vermeidet Überschwingen. **MIX** hat einen CV-Eingang.

**Color Ramp** setzt Luma oder einen einzelnen RGBA-Kanal in einen Farbverlauf um. Klicke in den Verlauf, um einen Farbstopp einzufügen, und ziehe ihn auf die gewünschte Position. Rechtsklick entfernt ihn. **Stop color** öffnet die RGBA-Regler für den ausgewählten Stopp. **Linear**, **Smooth** und **Constant** bestimmen den Übergang. **OFFSET** verschiebt den Abgriff entlang des Verlaufs, **MIX** blendet zum Original. Beide haben CV. Die Deckkraft des Verlaufs wird mit dem Eingangs-Alpha multipliziert.

Die nummerierten Buchsen **STOP COLORS 1–16** nehmen je eine eigene **Color Source** an. Die Nummern entsprechen den Stopps von links nach rechts im Editor. Alle gepatchten Farben werden gleichzeitig übernommen. Bei anderen Videoquellen wird das Pixel in der Bildmitte gelesen. **MOD STOP** bestimmt den Stopp für das monophone **POS CV** und die bisherige **COLOR**-Buchse. Hat der gewählte Stopp eine eigene Farbquelle, hat diese Vorrang. **POS CV** setzt die Position mit 0–10 V. Polyphone Kanäle folgen ebenfalls der Stopp-Reihenfolge. Der Editor zeigt die gespeicherten Werte, der Ausgang den modulierten Verlauf.

**Palette** ist der zweite Modus von Color Ramp. **HUE** verschiebt die Farben der Kosinuspalette, **CONTRAST** spreizt die Eingabewerte. Beide Regler haben CV. [Beispielpatch](Color%20Mask.vcv)

Beide Module speichern Kurvenpunkte und Farbstopps im Patch und verarbeiten das Bild in der Eingangsauflösung mit 16 Bit pro RGBA-Kanal. Für einen räumlichen Farbverlauf patche **Coordinates → Color Ramp → Monitor**.

## Islands

Verbinde **Reaction Diffusion OUT** mit **Islands MASK** und **COLOR** mit Monitor. THRESHOLD trennt helle Flächen vom Hintergrund. MIN AREA entfernt kleine Flecken. Mit 8-WAY zählen auch diagonal benachbarte Zellen als verbunden. ROWS bestimmt die Auflösung der Analyse. Bei niedrigen Werten können schmale Zwischenräume verschwinden.

TRACK vergibt die bisherigen IDs nach der größten Überlappung. Bei einer Teilung behält die am stärksten überlappende Fläche die ID. Ohne Überlappung entsteht eine neue ID. RESET startet die Zuordnung neu. SEED ändert die Zufallswerte, Farben und individuellen Verlaufsrichtungen.

Schicke ein bewegtes Bild an **Time Field IN** und **RAND** an **MAP**. Bei HISTORY 32, TIME 0 und DEPTH +100 % zeigt jede Insel einen eigenen Zeitpunkt. SIZE liefert die Fläche, CTR den Schwerpunkt, UV die lokalen Koordinaten und EDGE die innere Kontur. Verbinde GRAD mit **Relief HGT** und drehe SPREAD auf 180°, um jede Fläche anders zu neigen.

## Relief

Verbinde **Reaction Diffusion OUT** mit **HGT** und **Relief OUT** mit Monitor. Stelle HEIGHT auf 18 und drehe AZIMUTH von 0° auf 180°. Der Lichtpunkt im Kompass wandert von rechts nach links. Negative Höhe macht aus erhabenen Linien Vertiefungen. Mit ELEVATION hebst du das Licht an. In der Mitte des Kompasses steht es senkrecht über der Fläche.

Über COLOR färbst du die Oberfläche. RGH verändert die Rauheit lokal und MASK begrenzt die Beleuchtung. **NORM** am Eingang ersetzt die aus HGT berechneten Normalen. Bei angeschlossenem NORM hat HEIGHT keine Wirkung. Über den Ausgang NORM kannst du eine zweite Instanz mit derselben Oberfläche beleuchten. DIFF liefert das diffuse Licht, SPEC die Glanzlichter und SHADE die Summe aus diffusem Licht und AMBIENT.

## Reaction Diffusion und Flow Field

Verbinde **Reaction Diffusion OUT** mit Monitor und wähle unter **LOOKS** den Eintrag Labyrinth. Aus den Punkten wachsen verzweigte Linien. Die sieben Vorgaben setzen FEED, KILL und beide Diffusionsraten und starten die Simulation neu. SPEED bestimmt die Rechenschritte pro Sekunde, CELLS die Höhe des Simulationsrasters. Die Regler LEVEL und EDGE verändern nur die Darstellung.

**SEED** liest beim Neustart ein Bild als Ausgangsmuster ein. **INK** bestimmt, was ein Tasterdruck oder Trigger an INJECT ergänzt. Ohne Kabel entstehen neue Punkte. **MASK** begrenzt das Wachstum auf helle Flächen. **HOLD** friert die Entwicklung ein. Mit **RESET** beginnt das Wachstum erneut. Beim Laden eines Patches startet die Simulation frisch. **A** und **B** liefern die beiden Konzentrationen, **EDGE** die Grenzen des Musters.

Verbinde **Flow Field FLOW** mit **Reaction Diffusion FLOW**. Vortex lenkt das Wachstum im Kreis. Drehe DRIFT durch null, um die Richtung zu wechseln. Die Modi Radial, Waves, Curl und Uniform funktionieren ebenfalls ohne Eingang. Über RATE animierst du die Phase. RST setzt sie zurück.

Für eine zweite Variante verbindest du **Reaction Diffusion OUT** mit **Flow Field IN** und wählst Contour. Schicke FLOW an **Tile Sampler FLOW**. Die Kacheln folgen den Konturen des wachsenden Musters. Verwende zwei Flow-Field-Module, wenn du gleichzeitig die Simulation bewegen möchtest. So vermeidest du eine Rückkopplung.

FLOW kodiert X in Rot und Y in Grün. 50 % auf beiden Kanälen bedeutet Stillstand. ANGLE liefert eine Umdrehung als Graustufen, MAG die Vektorlänge. Für Vierteldrehungen ziehst du das FLOW-Kabel am Tile Sampler ab und patchst ANGLE über Video Quantizer mit vier Stufen und LOW auf ROT. Stelle TURN auf 360° und ANGLE am Tile Sampler auf 0°.

## Video Quantizer und Tile Sampler

**Video Quantizer** verarbeitet beliebige Videobilder und Maps. CHANNEL wählt RGB, Helligkeit oder einen einzelnen Kanal. RGB quantisiert jede Farbkomponente separat. ALPHA zeigt die Deckkraft als Graustufenbild. STEPS legt 2 bis 64 Stufen fest, auch per CV. GAIN verändert den Kontrast um Mittelgrau, OFFSET verschiebt anschließend die Helligkeit. Das Display zeigt die Kennlinie von FULL. LOW liefert die Untergrenzen der Stufen, HIGH die Obergrenzen und FULL verteilt die Werte von Schwarz bis Weiß.

**Tile Sampler** wiederholt SRC in einem Raster. Ohne Quelle zeigt jede Zelle einen weißen Keil. Die Bildwerte am Zellmittelpunkt steuern Größe (SCL), Winkel (ROT), Wahrscheinlichkeit (DEN), Farbe (RGB), Deckkraft (MASK) und Richtung (FLOW über Rot und Grün). JITTER versetzt die Kopien, SEED bestimmt die Zufallsverteilung.

Verbinde den Graustufenausgang von Noise mit Video Quantizer IN. Stelle STEPS auf 4 und verbinde LOW mit ROT. Bei ANGLE 0° und TURN 360° zeigen die Keile nach rechts, oben, links oder unten. Verbinde HIGH mit SCL und stelle SCALE auf 100 % für 25, 50, 75 und 100 % der Grundgröße. Verbinde FULL über Color Ramp mit RGB und wähle einen mehrfarbigen Verlauf mit linearer Interpolation.

### Quarter Turn · Probier STEPS = 8 aus

Im [Demo-Patch Quarter Turn](Quarter%20Turn.vcv) sind alle drei Ausgänge schon verkabelt. Drücke **Shift+7** und drehe am Video Quantizer **STEPS von 4 auf 8**. Achte beim nächsten Kick auf die diagonalen Keile. Bei TURN = 360° drehen sich die Kacheln jetzt in **45°-Schritten**. HIGH liefert **acht Größen von 12,5 bis 100 %** und FULL wählt **acht Farbabstufungen** aus dem Verlauf. Die vier Farbstopps bleiben stehen. Color Ramp berechnet die Zwischentöne.

Schalte zum Vergleich zurück auf 4. Drehst du SCALE auf 0 %, sind alle Keile gleich groß und die Richtungen lassen sich leichter vergleichen. Für stufenlose Drehungen verbindest du Noise direkt mit ROT.

## Format Master und Scatter

### Videokabel erkennen

Klicke mit der rechten Maustaste auf den Format Master mit der Anzeige **Active in this patch**. **Digital video cables** ist standardmäßig eingeschaltet. Schalte die Option aus, um die ursprünglichen Rack-Farben zu sehen. Der Patch speichert die Einstellung.

Kabel zwischen Signal-Cult-Videobuchsen haben eine breite Wicklung in der Signalfarbe und einen schmaleren Kontraststreifen. Schmale Ringe kennzeichnen skalare Rasterdaten, breite Ringe strukturierte Bild- oder Vektordaten. Beide Muffen tragen dasselbe Muster.

| Ringe | Farbkombination | Signal |
|---|---|---|
| 1 schmal | Silber + Dunkelviolett | Einzelkanal aus Split oder Alpha aus Color Synth |
| 2 schmal | Anthrazit + Weiß | Maske oder KEY aus Distance Field und SDF Boolean |
| 3 schmal | Orange + Schwarz | DIST oder einer der vier Operanden von SDF Boolean |
| 2 breit | Magenta + Schwarz | Vollbild, Koordinaten oder Feedback |
| Schmal–breit–schmal | Türkis + Schwarz | VEC-Szene mit Geometrie und Attributen |

![Alle fünf digitalen Kabeltypen im Rack](docs/cables/digital-comparison-dark.png)

[Vergleich mit hellen Panels](docs/cables/digital-comparison-light.png)

![Rack-Beispiel mit Pattern, Split, Join und Monitor](docs/cables/join.png)

Im Beispiel **Join** kreuzen sich Rot und Blau. Die vier Kanalkabel tragen je einen schmalen Ring. Am Ausgang von Join läuft wieder ein vollständiges Bild mit zwei breiten Ringen zum Monitor. Die Zifferntasten für die Rack-Palette sind davon unabhängig.

Normalerweise bestimmt der Ausgang die Kennzeichnung. Ziehst du ein Bild zu **MASK**, erscheinen an beiden Enden zwei schmale Ringe. An den Eingängen **A–D** von SDF Boolean sind es drei schmale Ringe.

**Wireworks** zeichnet gebündelte Kabel selbst. Löse den Kabelbinder, um die Markierungen wieder zu sehen. Falls bewegte Striche die Spiralwicklung überdecken, schalte in **Clarity** die Option **Animate cable directions** aus.

### Auflösung und Bildrate

Ein **Format Master** im Patch gibt Generatoren und Media die gemeinsame Auflösung. Das Auflösungsmenü zeigt Seitenverhältnis, Pixelmaße und Megapixel und bietet **Free**. **PREVIEW** legt die Taktung und Größe der Vorschau fest. Bei niedrigerer Rack-Bildrate können Vorschaubilder ausfallen. Die Offline-Ausgabe hat eine eigene Bildrate. Die Wiedergabegeschwindigkeit von Clips bleibt dabei erhalten. Ohne Format Master verwenden Generatoren ihre lokalen Einstellungen. Falls mehrere Master im selben Patch aktiv sind, führt der mit der niedrigsten Modul-ID.

Für Media ist **Fit** die Vorgabe. Das ganze Bild bleibt mit transparenten Rändern sichtbar. **Fill** füllt die Fläche und schneidet mittig zu. **Stretch** streckt auf die Projektmaße. **Pixel 1:1** zentriert das Bild ohne Skalierung. Jedes Media-Modul kann die Vorgabe im Kontextmenü überschreiben. Der Rastermodus von **Luma Drive** behält seine Pixelzahl für die CV-/Audio-Übertragung.

**Scatter** wiederholt das Eingangsbild auf einer transparenten RGBA-Fläche. **SCATTER** mischt zwischen Raster und Zufallspositionen. **COUNT**, **COLUMNS**, **SIZE**, **SIZE VAR**, **ROT VAR**, **SEED** und **OPACITY** bestimmen die Kopien. Jeder Regler hat CV. Bei gleichem Seed bleibt die Verteilung pro Frame stabil. [Beispielpatch](Format%20Master.vcv)

## Distanzfelder und Warp

**Distance Transform** berechnet aus einem Helligkeits-, Farb- oder Alphakanal ein Distanzfeld. THRESHOLD bestimmt die Kontur. RANGE, OFFSET und SOFTNESS arbeiten in Pixeln. DIST liefert den gesamten Verlauf, IN und OUT die beiden Seiten und EDGE die Kante. Die GPU nähert die Abstände mit Jump Flooding und einer zusätzlichen Verfeinerung an.

Patchidee für Glasverzerrung: Schicke KEY aus **Distance Field** in **Distance Transform**. Verbinde NX und NY mit MAP X und MAP Y von **Warp**. Wähle Vector und beginne mit 10 % auf beiden Achsen. Für eine Verzerrung entlang der Kontur schicke DIST an MAP X und wähle Contour.

## Effekte und GPU-Messung

**Time Field** mischt Bildzeitpunkte über einen linearen, radialen oder kreisförmigen Scan. MAP ersetzt den Scan durch Helligkeitswerte. Der Speicher umfasst bis zu 64 Frames bei maximal 256 MiB pro Modul für das Bildarchiv. Half und Quarter senken die Speicherauflösung. FREEZE hält die Historie an, RESET leert sie.

**Filter** bietet Gaussian Blur, Sharpen, High Pass, Sobel, Emboss, Median und Directional Blur. **Composite** simuliert PAL und NTSC mit Farbträger, Übersprechen, zeitlicher Phasenverschiebung und Zeilenstörungen.

Aktiviere im Kontextmenü von Format Master **GPU profiling**. Der Wert im Titel zeigt die geglättete GPU-Zeit des Moduls selbst. Öffne das Menü während der Wiedergabe erneut. Die zweite Zeit schließt neu berechnete Vorgänger ein. Die Speicherangabe in MiB schätzt den Platzbedarf der Rendertexturen. **Half-size live canvas** halbiert die Abmessungen des Live-Bildes und lässt die Exportauflösung unverändert. **Async readback** in Luma Probe kann CV und Audio verzögern. Die optionale GPU-Farbwandlung in Media unterstützt passend gekennzeichnete BT.709-Clips mit begrenztem Wertebereich und 4:2:0-Abtastung. Farbverläufe können dabei anders aussehen.

**WebM** nutzt VP9 in 10 oder 12 Bit und bei verbundenen Audiobuchsen Opus mit 48 kHz. Die Variante mit Alpha nutzt 8 Bit. FFmpeg benötigt libvpx-vp9 und für Ton libopus. Media erkennt die Alpha-Kennzeichnung und verwendet bei VP9 mit Transparenz den libvpx-Decoder.

## Bildmodulation

Coordinates, Distance Field, SDF Boolean, Field Oscillator, Color Synth, Noise, Interference Field, Vector Scope, Transfer Function, Pixelate, Warp, Distance Transform, Time Field, Filter und Composite haben vier FIELD-Eingänge. Jeder Regler kann eine Quelle von A bis D nutzen und ihren Wert addieren, multiplizieren oder als Ersatz übernehmen. Vorhandene Verbindungen liegen auf A. Strg-Rechtsklick auf einen unterstützten Regler öffnet unter Video field die Kanalwahl, Modulationstiefe, Offset, Unter- und Obergrenze, Polarität und Invertierung. Tiefe und Offset beginnen bei null. Die normale CV bestimmt den Grundwert. Die Bildmodulation erfolgt pro Pixel. Ohne Bild bleibt der Grundwert unverändert.

**Coordinates** bietet kartesische, polare und logarithmische Koordinaten sowie Kaleidoskop, Wiederholung, Spiegelung und Perspektive. In [HSV Oscillator.vcv](HSV%20Oscillator.vcv) steuert RAD den **Field Oscillator**. Dieser mischt zwei Wellenformen, eine Bildzeile als Wavetable oder einen Audioausschnitt. Bis zu fünf Stimmen und RGB-Phasen formen OUT.

**Color Synth** routet vier Bildkanäle und die RGBA-Komponenten von COLOR auf HSV, HSL, RGB oder Lab. Die Menüs mit Minuszeichen invertieren den Kanal. STEPS 1 bedeutet stufenlos. **Distance Field** kombiniert zwei aus 37 Formen per Morphing oder Mengenoperation. DIST zeigt die Kontur in Mittelgrau, innen dunkler und außen heller. **Noise** bietet 21 Typen, Kachelung, Loopdauer und Domain Warp.

### SDF Boolean und Output Transform

Verbinde die **DIST**-Ausgänge von bis zu vier Distance Fields mit **A**, **B**, **C** und **D**. Der erste belegte Eingang liefert die Startform. Die drei Menüs kombinieren das bisherige Ergebnis nacheinander mit B, C und D. Unbelegte Eingänge werden übersprungen. Für einen Ring mit Aussparung kannst du beispielsweise A und B mit **Union** verbinden und mit **Subtract** die Form C ausschneiden. **MORPH** und **SMOOTH** wirken je Eingang bei Morph bzw. den weichen Operatoren. Für mehr als vier Formen patche **DIST** weiter in ein zweites SDF Boolean. **KEY** liefert die fertige Maske, **GRAD** den Innenverlauf und **RINGS** die Konturlinien.

In beiden Modulen bestimmt **Fit** die Größe der kombinierten Kontur im sichtbaren Bild. **Fit Off** erhält die Position und Größe. **Fit X** zentriert und füllt die Breite, **Fit Y** die Höhe. Beide erhalten die Proportionen und können die andere Achse beschneiden. **Fit X&Y** passt beide Achsen getrennt an und kann die Form verzerren. **SCALE** wirkt danach. Mit Fit X und 80 % Scale wird die Form bei mittigem Drehpunkt 80 % der Bildbreite einnehmen. **LINK OUT XY** koppelt die Skalierung an X. **PIVOT X/Y** verschiebt den Dreh- und Skalierungsmittelpunkt, **POS X/Y** positioniert das Ergebnis. Alle Drehregler haben einen CV-Eingang. Für eine stabile Größe bei animierten Konturen wähle Fit Off.


**Vector Scope** zeichnet bis zu 16 polyphone XYZ-Spuren mit einstellbarem Nachleuchten. **Interference Field** liefert neben zwei unabhängigen Wellenfeldern das Mischbild und die Differenzphase. **Transfer Function** enthält zwölf Kennlinien einschließlich editierbarer RGB-Kurven und ein Histogramm. [Pixelate.vcv](Pixelate.vcv) zeigt das Raster mit quadratischen Blöcken. Im Rechteckmodus lassen sich beide Achsen getrennt modulieren.

## Raster Rupture

In [Rupture Lab.vcv](Rupture%20Lab.vcv) liefert Vector Scope das Quellbild für **Raster Rupture**. Interference Field gibt die Maske vor. Der Port übernimmt die beiden Original-GPU-Stufen für Druckmaterial und richtungsabhängige Rasterzerstörung sowie alle 36 Werks-Presets. Dazu gehören Kreuzrisse, Fasern, Echos, Erosion, Farbakzente, Xerox-Generationen und Bildgedächtnis. Bewegungsmodulation basiert auf der Differenz zum vorigen Quellframe. Die Effekt- und Verlaufsbilder verwenden 16 Bit pro RGBA-Kanal.

Die neun Maskenrouten haben jeweils einen bipolaren Einfluss und einen eigenen Winkel. Beide sind direkt am Panel steuerbar. Zusammen mit den 29 Effektreglern ergeben sich 47 CV-Eingänge. Maskenquelle, Farbkanal und Vorschau lassen sich am Panel wählen. **RESET** setzt Bildhistorie und Animation per Trigger zurück. Tintenfarbe und Bildtönung sowie Import und Export von Raster-Rupture-Preset-JSON liegen im Kontextmenü. Shader und Presets stammen aus SIGNAL CULT Raster Rupture. Die [Lizenz](LICENSE) liegt dem Plugin bei.

**INK** nimmt die Farbe eines Videoeingangs pro Pixel an. Alpha bestimmt den Anteil der gepatchten Farbe. Ohne Kabel gilt die Tintenfarbe des Presets oder der manuellen Einstellung. **Color Source** erzeugt dafür ein 16-Bit-RGBA-Bild aus RGB, CIELAB, HSV oder HSL mit gemeinsamem Alpha-Regler. Alle elf Regler haben eigene CV-Eingänge. HSV und HSL teilen sich HUE (0–360°) und SAT. VALUE steuert die Helligkeit in HSV, LIGHT die Helligkeit in HSL. Bei direkter CV entsprechen 0–10 V dem gesamten jeweiligen Reglerbereich. Lab-Werte werden nach sRGB konvertiert und am darstellbaren Farbraum begrenzt.

## Grid Rot

[Grid Rot.vcv](Grid%20Rot.vcv) verbindet **Vector Scope → Grid Rot → Monitor**. Grid Rot startet mit **Random Drops**. Die 28 Werks-Presets enthalten auch die fünf intensiven Looks IMPACT, CHROMA KNIFE, TIME SLAP, VOID PUNCH und CASCADE. **MOVE** wählt Vorwärtslauf, Rückwärtslauf, Zufall, LFO oder bis zu 16 unabhängige Drops. **GRID** blendet das Raster ins Bild ein. Die kleine Karte am Panel zeigt die Ausgangsflächen vor Verformung und Ausbreitung. **STEP** pausiert die Bewegung und geht einen Schritt weiter. **RESET** startet die Bewegung neu und leert den Speicher.

Links stehen Raster, Schaden, Cluster, Unterteilung, Zellgedächtnis, Ausbreitung und die Gewichtung nach Helligkeit, Kanten und Bewegung. Rechts liegen 13 Operatoren in zwei Reihen. Schalte einen Operator ein und erhöhe **WGT** über null. Das Gewicht bestimmt seine Auswahlwahrscheinlichkeit, **STR** die Stärke. Der Winkel unten gehört zu **OFFSET**. Bei einer Gewichtssumme von null greift die normale Bildstörung. Die sechs RGB-Reihenfolgen sind RGB, GBR, BRG, RBG, GRB und BGR.

Für Zeitversatz aktiviere **MEMORY**, stelle zum Beispiel **DELAY** im Speicherbereich ein und aktiviere rechts den zugehörigen Operator mit Gewicht und Verzögerung in Bildern. Das Preset **Time Mosaic** demonstriert die Zeitfunktionen. Der Ringspeicher umfasst 32 RGBA16-Bilder und bis zu 192 MiB pro Modul. Bei Bedarf sinkt die interne Auflösung der gespeicherten Bilder. Livebild, Alpha und Ausgabe behalten die Eingangsauflösung. Die 94 Regler haben separate CV-Eingänge und unterstützen Parametersperren. Der Patch speichert die Einstellungen, der Bildspeicher startet leer.

## Bucket Rot

[Bucket Rot.vcv](Bucket%20Rot.vcv) verbindet **Vector Scope → Bucket Rot → Monitor**. Die Matrix zeigt die 64 Speicherstufen. Klicke eine Zelle an oder patche **TAP CV**. Bei Vorwärtslauf und 12 Hz erreicht das erste Bild Stufe 16 nach 1,33 Sekunden. **REV SIGNAL** kehrt die Laufrichtung um. **FINAL ONLY** leert beim Einschalten die Kette und zeigt ausschließlich die letzte Stufe ohne Feedback oder Live-Anteil. Bis dahin bleibt der Ausgang schwarz.

**RIDE** bewegt die Störung mit dem gespeicherten Bild, **WAVE** läuft unabhängig davon. Die oberen und unteren Striche zeigen ihre Stärke. **AREA** begrenzt die Störung auf 1×1 bis 8×8 Bildbereiche. **MEMORY** begrenzt die lange Bildkante der Speicherstufen auf 320, 640 oder 960 Pixel und leert bei Änderungen die Kette. Der Ausgang behält die Eingangsauflösung. **CLOCK** ersetzt den internen Takt durch externe Impulse. Pro Bild werden maximal acht Schritte verarbeitet. **RESET** leert die Kette und setzt den Zufallsstartwert zurück. Alle elf Regler haben eigene CV-Eingänge.

Die vier Werks-Presets **Counterflow**, **Packet Train**, **Wandering Wave** und **Sine Drift** stammen wie die Schaltung und der Damage-Shader aus Signal Cult Bucket Rot.

## CRT SIM

In [CRT SIM.vcv](CRT%20SIM.vcv) führt **Vector Scope → CRT SIM → Monitor**. **CRT** und **Pixel** sind unabhängig schaltbar. Wenn beide an sind, wird das Pixelraster vor der Röhre ausgewertet. Das Modul übernimmt den WebGL-Effekt aus SIGNAL CULT mit zwölf Phosphormasken, zehn Rauschtypen, Scanlines, Strahlbreite, Optik, Chroma, monochromer Tönung, Bewegungsstörungen und dreistufigem Glow. Die Pixelstufe hat acht Rasterformen und sieben Paletten.

**Shift + Rechtsklick** auf den Regler MASK TYPE sperrt die gewählte Maske. Schloss und roter Ring zeigen die Sperre. Teste zwei Werks-Presets mit aktivierter CRT-Stufe. Der Maskentyp bleibt erhalten, andere Einstellungen dürfen sich ändern. Dieselbe Geste entsperrt den Regler. **Strg + Rechtsklick** öffnet am entsperrten Regler die CV-Einstellungen. Für einen bipolaren LFO wähle CV sets value, ±5 V und 100 % Depth. Add to knob addiert die Modulation zum Grundwert.

Alle **26 Original-Presets** sind enthalten. Das Kontextmenü unterstützt Import und Export im CRT-SIM-JSON-Format. **Mix** steuert die Mischung, **Split** zeigt links das Original und rechts den Effekt. Alle 71 Parameter haben einen CV-Eingang, auch Schalter und diskrete Auswahlen. Die Animation folgt der Rack-Zeit. Der GPU-Ausgang übernimmt Auflösung und Alpha der Quelle und nutzt normiertes 16-Bit-RGBA im SDR-Modell der Browserfassung.

## Broken FM

Öffne [Broken FM.vcv](Broken%20FM.vcv) oder patche **Pattern / Media → Broken FM → Monitor**. **PM** verschiebt die Phase anhand der lokalen Bildhelligkeit. **FM** integriert die Helligkeit entlang der gedrehten Scanlinie und ändert so die lokale Trägerfrequenz. Über **MOD IN** kann ein zweites Video die Modulation übernehmen. **Frequency**, **Phase Depth**, **Scan Angle**, **Line Width**, **Mix** und **FM Dev** haben jeweils einen CV-Eingang. Die GPU rechnet die Scanlinien in 32-Bit-Fließkomma und begrenzt bei großen Frames das interne Raster. Die Ausgabe folgt Größe und Alpha des Haupteingangs und verwendet 16-Bit-RGBA.

Wähle **Audio** als Träger oder lade **28 Audio Trace**. **AUDIO IN** liest den ersten Kanal eines Rack-Kabels mit ±5 V bei der aktuellen Engine-Samplerate und zeichnet die Wellenform entlang der Scanlinien. Ohne Kabel liefert das Original-Demosignal die Wellenform. Bei einer Live-Quelle liegt ungefähr die halbe Audio-Pufferdauer zwischen Eingang und Bildmitte, etwa 171 ms bei 48 kHz.

Alle 56 Original-Presets sind unter **Phase modulation** und **Frequency modulation** auswählbar. Die Reglergruppen am erweiterten Panel legen Trägerform, Luma- und Farbverarbeitung, Jitter, Drift, Dropout, Feedback und Phosphor-Nachleuchten offen. Jeder Drehregler hat einen CV-Eingang. Im Kontextmenü stehen Farbmodus, Feedback-Modell, Feedback-Einspeisung und Dropout-Stufe. **Preview** kennzeichnet Looks, die unter anderem die externe Modulationsmatrix oder Time Jitter verwenden. Time Jitter verändert in Rack die Zeitbasis der Effektbewegung. Preset und Reglerwerte werden im Rack-Patch gespeichert.

**COLOR MODE**, **FEEDBACK MODEL**, **FEEDBACK INJECTION** und **DROPOUT STAGE** stehen direkt am Panel. Die PM- und FM-Formeln, der Demo-Träger und die Werkspresets stammen aus SIGNAL CULT Broken FM von Signal Cult und Contributors. Die Lizenz liegt bei [LICENSE](LICENSE).

## Farbkanäle

- **Split** gibt vier separate Graustufenbilder aus. **RGBA** liefert Rot, Grün, Blau und Alpha. **Lab + Alpha** interpretiert die Eingabe als sRGB und liefert CIELAB mit D65-Referenzweiß. L* 0–100 entspricht Schwarz bis Weiß. Bei a* und b* liegt der Neutralpunkt bei Mittelgrau. **HSV + Alpha** und **HSL + Alpha** liefern Farbton, Sättigung, Value bzw. Lightness und Alpha. Schwarz bis Weiß entspricht beim Farbton einer ganzen Drehung (0–360°). Grautöne liefern Farbton und Sättigung 0.
- **Join** setzt die Helligkeiten der vier Eingänge im gewählten Farbraum zu RGBA zusammen. Wähle an Split und Join denselben Modus und verbinde die Buchsen von oben nach unten. In **RGBA** sind freie Farbkanäle schwarz. In **Lab + Alpha** gilt für freie Eingänge L* = 0, a* = 0 und b* = 0. Für ein Graustufenbild genügt L*. Bei HSV und HSL zählen freie Farbkanäle als 0. Für ein Graustufenbild genügt VALUE bzw. LIGHT. Freies Alpha ergibt volle Deckkraft. Die Auflösung folgt dem ersten belegten Eingang von oben.

Alpha bleibt zwischen den Videomodulen als eigener Kanal erhalten. Der Monitor zeigt Transparenz vor Schwarz. Für Aufnahmen mit Transparenz wähle ein Format mit **+ Alpha**.

**Luma Probe** macht einen Bildkanal als Spannung nutzbar. Patche beispielsweise den R-Ausgang von **Split** im Modus **RGBA** in **Luma Probe**. **Scan row** wählt die Bildzeile von oben nach unten. **CV position** wählt die Stelle in dieser Zeile, deren Helligkeit als **0–10 V** am CV-Ausgang anliegt. **Audio pitch** bestimmt die Frequenz, mit der die Zeile als periodische **±5-V-Wellenform** gelesen wird. Eine gleichmäßig helle Zeile ergibt eine konstante CV und einen stummen Audioausgang. Zeile und Position lassen sich per CV verschieben. Im Modus **Add to knob** addiert der Pitch-Eingang 1 V/Oktave.

**Luma Drive** macht aus **0–10 V** oder **±5 V** ein Graustufenbild. Im Modus **Level** bestimmt die momentane Spannung die Helligkeit der gesamten Fläche. Die Videoauflösung lässt sich per Preset oder frei einstellen.

Der Modus **Raster** verarbeitet ein ganzes, verkleinertes Bild mit einem Rack-Sample pro Pixel. Der Beispielpatch [Raster Loop.vcv](Raster%20Loop.vcv) bearbeitet den Rotkanal über VCV 8vert.

1. Wähle **Raster** und dieselbe Rastergröße auf **Luma Probe** und **Luma Drive**.
2. Patche **CV OUT** oder **AUDIO OUT** über dein Rack-Modul an **SIGNAL**. Wähle am Empfänger **0–10 V** für den CV-Ausgang oder **±5 V** für Audio.
3. Verbinde **SYNC OUT** direkt mit **SYNC IN**. Stelle **Sync delay** auf **1 Sample** pro zusätzlichem Rack-Modul im Signalweg, falls das Modul keine weitere Verzögerung einführt.
4. Patche **Luma Drive → Join** an den gewünschten Kanal.

Bei 48 kHz ergeben **64 × 36** ungefähr **20,8 Rasterbilder pro Sekunde**. Bei mehreren Farbkanälen kann ein Scanner den Takt vorgeben. Verbinde dazu seinen **SYNC OUT** mit **SYNC IN** der anderen Scanner. Jeder Empfänger erhält **SYNC OUT** seines eigenen Scanners. Filter, Verzögerungen und andere Audioeffekte können die Helligkeit benachbarter Pixel beeinflussen. Ohne Sync-Eingang tastet der Empfänger frei laufend ab und kann auch eine beliebige CV- oder Audioquelle als Rasterbild darstellen.

## Media

Für den Export benötigt Recorder `ffmpeg.exe`. Für Videoclips und animierte GIFs in Media installiere auch `ffprobe.exe` zum Auslesen der Metadaten. Die [offizielle FFmpeg-Downloadseite](https://ffmpeg.org/download.html) verlinkt [Windows-Builds von Gyan](https://www.gyan.dev/ffmpeg/builds/). Entpacke das ZIP „release essentials“. Füge den vollständigen Pfad zum entpackten Ordner `bin` deinem Windows-Benutzerpfad `Path` hinzu. Öffne ein neues Terminal und prüfe mit `ffmpeg -version` und `ffprobe -version`, ob beide Programme gefunden werden. Starte Rack neu.

**Media** lädt Standbilder, SVG und Videoclips über denselben **Video Out**. Öffne eine Datei über **Load image, SVG or video…** und patche den Ausgang direkt an **Monitor** oder ein Effektmodul. Das Panel zeigt Dateiname, Pixelmaße und Megapixel. Der Patch speichert den Dateipfad sowie Play/Pause und Loop. Die Quelldatei bleibt auf der Festplatte.

**Pingpong** · Schalte LOOP ein und wähle per Rechtsklick auf Media **Ping-pong loop**. Bild und Clipton laufen von IN nach OUT und zurück. **Pulses per clip** gilt für eine Richtung. Bei 32 Pulsen und 80 BPM dauert der ganze Durchlauf 48 Sekunden. PLAYHEAD CV steuert die Position weiterhin direkt. FFmpeg lädt frühere Bilder im Hintergrund. Bei mehr als 2.073.600 Pixeln nutzt Pingpong eine kleinere Live-Vorschau (1280 × 720 bei UHD). Der Offline-Recorder liest die Originalbilder in voller Auflösung.

Bei Clips steuern **Play/Pause**, **Loop** und **RESET** die Wiedergabe. Daneben sitzt jeweils ein Trigger-Eingang. **TRIM IN** und **OUT** setzen die Grenzen des Ausschnitts in Prozent der Cliplänge. Beide Regler haben CV (0–10 V). IN 80 % und OUT 20 % spielt rückwärts. Bei gleichen Werten hält das Bild. **Playhead** durchfährt mit 0–10 V den Ausschnitt von IN nach OUT. Auch Clock und Loop beziehen sich auf diesen Bereich. Trimmen setzt eine bekannte Cliplänge voraus. **FPS CV** setzt 0–100 Wiedergabebilder pro Sekunde bei 0–10 V. 0 V hält das aktuelle Bild, und ohne Kabel gelten die Zeitstempel des Clips. **RESET** springt zu IN. Bei anliegendem Playhead-CV übernimmt die Position wieder, sobald sich die Spannung ändert.

**CLOCK** synchronisiert den Clip mit steigenden Triggerflanken. Nach zwei Flanken steht die Pulsdauer fest. **Pulses per clip** legt die Länge des Loops fest. **Frame hold** wiederholt oder überspringt Quellframes, **Frame blend** überblendet benachbarte Frames anhand ihrer Zeitstempel. Die Einstellung gilt für Clock und Playhead. Media fragt Positionen im Projekttakt ab und hält zuletzt dekodierte Frames für wiederholtes Scrubbing in einem begrenzten Cache. Ein gepatchter Playhead hat Vorrang, danach folgen lokale Clock, Projekt-Clock und FPS CV. Clock und Playhead benötigen einen Clip mit bekannter Dauer. Für doppeltes Wiedergabetempo eines 24-fps-Clips patche 4,8 V an **FPS CV**.

Mit FFmpeg läuft ein animiertes GIF als Clip und lässt sich über Playhead positionieren. Ohne FFmpeg erscheint sein erstes Bild. SVG wird aus Vektorpfaden als Standbild rasterisiert. SVG-Animationen bleiben statisch und Text sollte als Pfad vorliegen. Rasterbilder und Videos unterstützen bis zu 4096 Pixel pro Seite. Größere SVGs werden proportional verkleinert.

Bei installiertem **FFmpeg** lädt Media 10- und 12-Bit-Clips über einen 16-Bit-Decodierpfad. Dazu müssen `ffmpeg.exe` und `ffprobe.exe` auf dem Windows-`PATH` liegen, wenn Rack startet. Hohe Quellbittiefen behalten ihre Abstufungen beim Decodieren und beim Upload in die normierte 16-Bit-Quelltextur. Clips mit bekannter 8-Bit-Quelle gehen über einen kleineren Bilddatenstrom in die 16-Bit-Textur. Die Anzeige nennt die erkannte Quellbittiefe. Falls die Programme fehlen, nutzt Media für Clips den Windows-Decoder und zeigt dessen 8-Bit-Ausgabe am Panel an. Für Ton benötigt Media beide Programme und eine bekannte Clipdauer.

**L, R und POLY** starten die Audiodecodierung, sobald du ein Kabel anschließt. Warte vor der Aufnahme auf die Kanalzahl im Display. Media verwendet die erste Tonspur mit einem bis acht Kanälen. Mono liegt auf L und R, Mehrkanalton wird für L und R auf Stereo gemischt. POLY liefert die einzelnen Kanäle in Decoder-Reihenfolge mit ±5 V bei Vollaussteuerung. Bei Standard-7.1 sind das vorne links, vorne rechts, Center, LFE, hinten links, hinten rechts, seitlich links und seitlich rechts. Mit [VCV Split](https://library.vcvrack.com/Fundamental/Split) trennst du die Kanäle.

Beim Rückwärtslauf hörst du den Ton rückwärts. Die Geschwindigkeit beeinflusst die Tonhöhe. Bei Pause, stehendem Playhead oder fehlender Tonspur bleiben die Audioausgänge still. Bei großen Positionssprüngen kann der Ton kurz aussetzen, bis der Puffer gefüllt ist. Verbinde OUT mit Monitor und L/R mit dem Stereomixer. Vertausche IN und OUT, um den Richtungswechsel zu hören und zu sehen.

Generatoren und die meisten Effekte arbeiten mit **RGBA16F**. Diese Texturen runden präzise Quellwerte auf die darstellbare Float16-Stufe. Grade, Transform, die Kanalmischer und Luma Drive nutzen normierte 16-Bit-Texturen. Media speichert auch über WIC als 16-Bit-RGBA eingelesene Rasterbilder in einer normierten 16-Bit-Quelltextur. SVG wird mit 8 Bit pro Kanal rasterisiert.

## Video Send und Video Receive unter Windows

**Video Send** veröffentlicht das Bild am Videoeingang IN in der Auflösung der Quelle. Klicke oben auf den Sendernamen, gib einen eindeutigen Namen ein und bestätige mit Enter. Wähle den angezeigten Namen in der empfangenden Spout-Anwendung. Ein Monitor ist dafür nicht nötig. Bypass oder das Abziehen des Kabels beendet die Übertragung.

**Video Receive** zeigt unter „Active sender“ den aktiven Spout-Sender. Wähle im Menü einen konkreten Namen für eine feste Zuordnung. Wenn der Sender pausiert oder verschwindet, bleibt der Name gespeichert. Sobald der Sender wieder verfügbar ist, verbindet sich das Modul erneut. Verbinde OUT mit Monitor oder einem Effekt.

Für einen Test in Rack verbinde Pattern mit Video Send und Video Receive mit Monitor. Wähle den Namen von Video Send in Video Receive. Bei einem auf dem Kopf stehenden Bild aktiviere im Kontextmenü eines der beiden Module „Flip vertically“. Spout überträgt hier nur das Livebild einschließlich Alpha. Audio bleibt separat. Verwende für reproduzierbare Offline-Exporte eine aufgezeichnete Quelle.

## Recorder

Warte vor der Aufnahme, bis alle Media-Quellen geladen sind. Der Take speichert für jedes Ausgabebild die Auswahl der Quellbilder und deren Überblendung. Bei langsamer Decodierung können sich Bilder wiederholen. Ein Dateiwechsel beendet die Aufnahme. Bewahre die Originaldateien unverändert am selben Ort auf. Der Renderer liest sie bei jedem Export erneut. Verbinde Media L und R mit L/MONO und R am Recorder. Der Recorder bleibt stereo. Mische einzeln bearbeitete POLY-Kanäle vor der Aufnahme auf Stereo.

### Projektordner im Format Master

Klicke im **Format Master** auf **Set project folder…** und wähle den Basisordner auf einem Laufwerk mit ausreichend freiem Platz. Beim ersten manuellen Aufnahmestart ohne gültiges Ziel öffnet sich die Auswahl auch automatisch. Abbrechen startet keine Aufnahme. Ein CV-Trigger öffnet keinen Dialog. Prüfe deshalb vor dem ersten Trigger die LED.

- **Grün** bedeutet, dass die Projektordner erreichbar sind und Dateien annehmen können. Prüfe den freien Platz zusätzlich.
- **Rot** bedeutet, dass das Ziel fehlt oder nicht beschreibbar ist. Verbinde das Laufwerk wieder oder wähle ein anderes Ziel. Der Recorder weicht nicht auf einen anderen Speicherort aus.
- **Project folder → Open project folder** öffnet den aktuellen Patchordner. Über **Set project folder…** kannst du den Basisordner wechseln. Die Aktionen stehen auch im Kontextmenü des Format Masters.

Wenn du etwa `D:\Videos` wählst und `Blacker Vespers.vcv` öffnest, entsteht folgender Aufbau.

```text
D:\Videos\Blacker Vespers\
  Takes\
    Blacker Vespers-2026-12-18_20-15-00.sctake
  Videos\
    Blacker Vespers-2026-12-18_20-15-00-1080p.mp4
    Blacker Vespers-2026-12-18_20-15-00-4K.mp4
  Temp\
```

**Takes** enthält die Aufzeichnungen für spätere Exporte. Bewahre die `.sctake` zusammen mit deinem Patch auf. **Videos** enthält fertige Offline-Exporte aller Formate. Für MP4 wählst du HEVC. Offline-Exporte tragen die Auflösung im Namen. Bei Namenskollisionen vergibt der Recorder zusätzliche Nummern.

**Temp** enthält laufende Takes (`.part`) und Arbeitsdateien für Bild und Ton. Warte vor dem Verschieben oder Abziehen des Laufwerks auf **Saved** oder **Take saved**. Nach erfolgreichem Abschluss verschwinden die zugehörigen Arbeitsdateien. Nach einem Absturz können Reste bleiben. Sichere sie bei Bedarf und lösche sie erst, wenn alle Recorder beendet sind. Eine `.part` ist kein fertiger Take.

Die Wahl gilt für alle Recorder im lokalen Rack-Profil. Der Basisordner steht in `SignalCult-recorder-paths.txt` und wird nicht im Patch weitergegeben. Ein bisher gewählter Aufnahmeordner dient als Basis. Der frühere separate SSD-Pfad entfällt. Der Patchname bestimmt den Unterordner, ungespeicherte Patches verwenden `Untitled`. Gleichnamige Patches teilen sich den Ordner. Speichern unter einem neuen Namen oder ein Wechsel des Basisordners lässt vorhandene Dateien am alten Ort. Laufende Aufnahmen und Exporte behalten ihr Ziel. Die Rack-Datei selbst speicherst du weiterhin in Rack.

### Vom Take zur MP4

1. Verbinde **VIDEO** und bei Bedarf **L/MONO** und **R** am Recorder. Mono links wird auf beide Kanäle kopiert. ±5 V entsprechen Vollaussteuerung. Für die Videodatei muss `ffmpeg.exe` im Windows-PATH verfügbar sein.
2. Stelle im aktiven Format Master unter **PREVIEW** die Arbeitsauflösung und Bildrate ein. Für eine leichte Vorschau kannst du unter **Free** 640 × 360 und daneben 15 fps wählen.
3. Wähle unter **OUTPUT** beispielsweise **1080p** oder **4K UHD**, **24 fps** und **MP4 · HEVC (CPU)**. Eine kompatible NVIDIA-Karte und FFmpeg mit HEVC-NVENC erlauben **MP4 · HEVC (NVENC)** mit 10 Bit. CPU-HEVC erlaubt 10 oder 12 Bit. MP4 enthält AAC-Ton. Weitere Optionen sind MKV mit FFV1, MOV mit ProRes und WebM mit VP9. Die mit **+ Alpha** markierten Formate erhalten Transparenz. Bei fester Bittiefe bleibt die Anzeige gesperrt.
4. Wähle **Save and render** für den automatischen Export. Die Vorgabe **Save take only** wartet nach dem Speichern auf **Render take**. Alle Recorder folgen demselben aktiven Master. Die Einstellungen des Masters werden mit dem Patch gespeichert. Prüfe bei älteren Patches die Ausgabe im Master vor der ersten Aufnahme.
5. Im Modus **Manual** drückst du **REC / STOP** vor dem Start der Performance und erneut am Ende. Zwei positive Trigger an der Buchse daneben wirken ebenso. Der Recorder schreibt Stereo, Parameteränderungen und anliegende Steuersignale fortlaufend in einen Take. Es gibt keine feste Zeitgrenze.
6. Bei **Save and render** beginnt der Export nach dem erfolgreichen Speichern. Der Recorder zeigt Fortschritt, Bildzähler, Geschwindigkeit, Laufzeit und geschätzte Restzeit. **Cancel render** bewahrt die Aufnahme. Im Kontextmenü des Masters zeigt **Show render on connected monitors** den Export auf Monitoren, die am selben Videoausgang wie der Recorder hängen.
7. Warte auf **Saved** und öffne über **Project folder → Open project folder** den Ordner **Videos**. Die Dateinamen enthalten Patchname, Datum, Uhrzeit und Auflösung.

### Mit dem Transport aufnehmen

Wähle im Master **Arm for RUN gate** und verbinde das RUN-Gate des Patches mit der Triggerbuchse am Recorder. Stelle RUN aus und setze den Patch zurück. Drücke **REC / STOP** zum Scharfschalten. Bei **WAITING FOR RUN** startet die nächste steigende Flanke die Aufnahme. Die fallende Flanke beendet sie. Ein kurzer Puls erzeugt nur eine kurze Aufnahme. Ein zweiter Tastendruck vor RUN hebt die Bereitschaft auf.

### Einen Take erneut rendern

Wähle **Project folder → Select take…** im Master für den gewünschten Recorder. Stelle im Master Größe, Codec und Bittiefe ein und drücke am Recorder **Render take**. Der Export übernimmt die beim Aufnahmestart gespeicherte Ausgabe-Bildrate. Änderungen der FPS gelten für neue Takes. Ein importierter Take exportiert in das aktuelle Projekt. Die Originalaufnahme bleibt erhalten.

### Zufall und Grenzen der Wiedergabe

Der Take enthält die tatsächlichen Werte externer Zufalls-CVs an den Eingängen der Videokette und das aufgezeichnete Audio. Ein externer Zufallsgenerator muss dafür keinen zweiten identischen Durchlauf liefern. Scatter berechnet seine Verteilung aus dem Seed. Ein intern erzeugter Zufallswert ohne gespeicherten Zustand lässt sich aus einem Patch allein nicht rekonstruieren.

Der Renderer initialisiert Generatoren und Feedback-Bildspeicher neu. Nimm deshalb ab dem Reset auf und plane bei Bedarf Vorlauf ein. Bei anderer Auflösung oder Taktung kann Feedback von der Vorschau abweichen. Die früheren Take-Lab- und Benchmarkformate werden nicht unterstützt. Bei geänderter Verkabelung, Bypass, einem Wechsel der Audio-Uhr oder einem vollen 16-MiB-Schreibpuffer kann die Aufnahme vorzeitig enden. Bei einem Fehler startet kein automatischer Export. Prüfe einen eventuell gespeicherten Teil-Take vor dem manuellen Rendern.

## CV und Panels

**Strg + Rechtsklick** (macOS **⌘ + Rechtsklick**) öffnet **CV modulation…** an allen Reglern mit CV, einschließlich der Layer-, Gruppen- und Master-Fader in Blend+. Das gleiche Fenster öffnet sich über **CV modulation…** im regulären Rechtsklick-Menü. Standardmäßig setzt ein gepatchtes CV-Kabel den Wert direkt. Für diesen Modus decken wahlweise **0–10 V** oder **±5 V (bipolar)** bei voller Tiefe den gesamten Parameterbereich ab. **Add to knob** addiert die CV wie gewohnt zum Reglerwert. **DEPTH** stellt die Stärke ein, **Inverted** kehrt die Richtung um. **OFFSET** verschiebt den modulierten Wert um −100 bis +100 Prozentpunkte des Parameterbereichs und wirkt bei gepatchtem CV in beiden Modi. Die Einstellungen werden pro Regler im Patch gespeichert.

Mit Strg + Rechtsklick (macOS ⌘ + Rechtsklick) auf einen CV-Regler öffnest du das Modulationsmenü. Unter **Signal Cult Video default range** wählst du für neue Module von Signal Cult Video im Rack-Profil 0–10 V (Werkseinstellung) oder ±5 V. Bestehende Module behalten ihre Einstellungen. **Direct CV range** ändert nur den aktuellen Regler. Patches und Presets laden ihre gespeicherten Bereiche. Die Auswahl gilt nur für **CV sets value**.

Ziehe die Mitte eines entsperrten CV-Drehreglers nach oben oder unten, um den Grundwert zu ändern. Die weiße Markierung zeigt diesen Wert. Ziehe am Außenring, um **Influence** von −100 % bis +100 % einzustellen. Negative Werte kehren die Modulation um. Ein Doppelklick auf die Mitte stellt den Parameterstandard wieder her. Ein Doppelklick auf den Außenring oder **Clear Influence** im Kontextmenü setzt nur die Modulationstiefe auf 0 %. Bei angeschlossenem CV gilt dann für **CV sets value** die Mitte und für **Add to knob** der Grundwert. **Offset** wirkt weiterhin in beiden Modi. Bei angeschlossenem CV zeigt der helle Punkt den aktuellen Wert. Formatmenüs wie Auflösung, Bittiefe und Aufnahme-FPS stellen das Format ein. Das Signal-Cult-Rot kennzeichnet Titel, Menüs und aktive Anzeigen im Light- und Dark-Theme.

Bei Blend+ zeigt die dunkle rote Spur rechts neben dem Fader, dass CV anliegt. Der helle Abschnitt zeigt den erreichbaren CV-Bereich. Der Punkt und die Prozentanzeige zeigen den aktuellen Wert. Wenn **CV sets value** aktiv und ein CV-Kabel gepatcht ist, erscheint der Griff für den gespeicherten Wert gedimmt. Ziehe an der Spur rechts nach oben für positive und nach unten für negative Modulation.

Die Standardtitel verwenden Oxanium mit dem Signal-Cult-Signet. Broken FM, Raster Rupture und CRT SIM tragen ihre eigenen Kopf-Logos. Die [Oxanium-Lizenz](licenses/Oxanium-OFL.txt) liegt dem Plugin bei.

Bei **Broken FM**, **Raster Rupture**, **Grid Rot**, **Bucket Rot** und **CRT SIM** friert **Shift + Rechtsklick** einen Drehregler auf seinem Grundwert ein. Ein Schloss über dem Regler, ein roter Ring und die rote Beschriftung zeigen die Sperre an. Modulinternes Preset, CV und Bedienung am Regler wirken erst nach dem Entsperren wieder. Ein zweiter Shift-Rechtsklick oder **Unlock parameter** im Rechtsklick-Menü hebt die Sperre auf. Rack speichert sie im Patch.

## Auflösung

Am **Pattern** öffnet die Auflösungsanzeige das Menü. Die Presets sind nach 16:9, 9:16, 4:3, 3:2, 1:1 und 21:9 gruppiert. Jeder Eintrag und die aktuelle Anzeige zeigen die Megapixel und die exakten Pixelmaße.

Unter **Free…** lassen sich Breite und Höhe unabhängig von 1 bis 4096 Pixel eingeben. Tab wechselt das Feld, Enter übernimmt beide Maße. Preset und freie Maße werden im Patch gespeichert. **Warp** und **Feedback** übernehmen das Format ihres Hauptbildes. Eine anders formatierte Warp-Maske wird über das Hauptbild gestreckt.

## Build

Der Windows-x64-Build nutzt MSYS2 MinGW64 und das Rack SDK 2.6.6.

```sh
make RACK_DIR=/pfad/zum/Rack-SDK dist
```

### Lokaler Test und Quellpaket

Der Offline-Build legt das ZIP mit den Beispielpatches, dem visuellen Handbuch und `signal cult.vcvm` unter `release/v<Version>/` ab. Dort entstehen auch die separaten HTML-Downloads und `SHA256SUMS.txt`. Lege das fertige Plugin vor dem Build in diesen Ordner, damit seine Prüfsumme enthalten ist. `--site` erzeugt nur die Webfassung.

Das Offline-Handbuch benötigt Python ab 3.10, Pillow mit WebP-Unterstützung und FFmpeg mit libvpx-vp9 und libopus im PATH. Der Standardlauf verwendet die einzelnen Aufnahmen aus `docs/captures/` und benötigt keine lokale Rack-Installation. Nach dem Klonen lädt `git lfs pull` die PNG-, WebP- und WebM-Dateien. Die Metadaten liegen direkt in Git. Ein zusätzliches Aufnahmeverzeichnis als Positionsargument von `docs/build.py` importiert ausgewählte Dateien. Die großen MP4-Dateien sind optional. Ohne sie spielen die eingebetteten Videos.

Im MinGW64-Terminal mit gesetztem `RACK_DIR`, Rack-Laufzeitbibliotheken und FFmpeg im PATH:

```sh
python -X utf8 docs/build.py
python -X utf8 tools/stage.py ../signal-cult-video-source
```

Der zweite Befehl erzeugt einen neuen Ordner außerhalb des Projekts. Er enthält nur die vorgesehenen Quelldateien, Handbuchdaten und Tests. Bereits vorhandene Ziele werden abgewiesen. Vor der Weitergabe die enthaltenen Medien und die jeweiligen Rechte prüfen.

Für den Recorder-Test aus dem Projektordner ein leeres Arbeitsverzeichnis verwenden:

```sh
testdir=$(mktemp -d)
g++ -D_USE_MATH_DEFINES -std=c++17 -O2 -I"$RACK_DIR/include" -I"$RACK_DIR/dep/include" -Isrc tests/recorder.cpp -L"$RACK_DIR" -lRack -lole32 -o "$testdir/check.exe"
(cd "$testdir" && ./check.exe)
python tests/check_audio.py "$testdir"
```

Der Test prüft einen blockierten Encoder, zwei aufeinanderfolgende Aufnahmen und die Position eines Pegelwechsels nach einem Audioüberlauf. Fehlende Samples werden durch Stille ersetzt. Die nachfolgenden Samples bleiben synchron.

## Theia Bridge · experimentell

**Instabil. Speichere vor dem Test eine Kopie.** Die Bridge greift auf die interne Grafikdarstellung von Theia und NanoVG zu. Ein Update kann zu einem schwarzen oder eingefrorenen Bild oder zu einem Absturz von Rack führen. Getestet mit den unveränderten Library-Versionen von Theia 2.0.0 und 2.1.0 und Rack 2.6.6 unter Windows x64. Keine Aufnahme über Recorder, kein Offline-Rendering, keine garantierte Bildsynchronität.

Platziere Theia Output links, die 14 HP breite Bridge in der Mitte und eine leere Theia Source rechts in derselben Reihe. Lasse pro Seite höchstens 1 HP Abstand. Für eine Richtung genügt der jeweilige Nachbar. VIDEO IN überträgt 1280 × 720 RGB an Source. VIDEO OUT übernimmt das Bild von Output. Ein selbst gewähltes Bild hat Vorrang. Mit Clear im Kontextmenü von Source gibst du die Verbindung wieder frei. Theia kann den lokalen Pfad von SC-Live.png im Patch speichern. Nach einem Rechnerwechsel gegebenenfalls Clear wählen. Beim Trennen kann das letzte Bild stehen bleiben.

Die Bridge prüft beide Richtungen unabhängig von der Versionsnummer. Andere Versionen sind ungetestet. NO PATH meldet eine unbekannte Dateieinstellung in Source. NO IMAGE bedeutet, dass sich das Display von Output nicht auslesen lässt. Für [Spout](https://rewired.github.io/signal-cult-rack/video/#theia) verbindest du VIDEO OUT mit IN an Video Send und wählst im Empfänger den Namen unter Sending.

[Tape Loop und benötigte Module](https://rewired.github.io/signal-cult-rack/video/#Splice) · RUN startet die Sequenz. Zum Neustart RUN ausschalten und RST kurz drücken. Umschalt+1 führt zu Result und RUN/RST, Umschalt+5 zu Pulse rings, Umschalt+6 zu Two-way und Umschalt+7 zu Pulse score.
