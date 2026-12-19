# Signal Cult Patchport

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-vcv/) · [Deutsch](#deutsch)

Patchport is a standalone VST3 host for VCV Rack 2 on Windows x64.
Each instrument or effect runs in its own worker process. Map CV to VST3
parameters, add CV inputs and audio outputs with sidecars, or convert
polyphonic triggers to notes with Patchport Trigger Notes.

Patchport has its own package and release cycle. Its Rack plugin ID remains
`Patchport`, so existing patches and presets keep their module references.

## Deutsch

Patchport ist ein VST3-Host für VCV Rack 2 unter Windows x64. Er lädt Instrumente
und Effekte in einem separaten Prozess und verbindet VST3-Parameter und
Audiobusse mit Rack. Zusätzliche CV-Eingänge und Audioausgänge lassen sich
über Sidecars andocken.

Host und Sidecar folgen der Panel-Einstellung von Rack unter **View → Use dark panels if available**.

## Patchen

1. Über **Load VST3** den Plugin-Browser öffnen. Suche und Gruppen helfen bei der Auswahl. Weitere Suchordner lassen sich im Browser hinzufügen und werden im Rack-Benutzerprofil gespeichert. Patchport erkennt sowohl einzelne VST3-Dateien als auch Bundles. Das Öffnen läuft im Hintergrund und das Display zeigt den Ladestatus. **Editor** öffnet die native Oberfläche des geladenen Plugins in dessen Hilfsprozess.
2. Effekte am linken Stereopaar **IN L/R** einspeisen. Das rechte Stereopaar **OUT L/R** führt den Hauptausgang. Instrumente über polyphones **V/OCT**, **GATE** und optional **VEL** spielen.
3. **CLOCK** synchronisiert das VST3 zur externen Clock. Im Rechtsklick-Menü unter **Clock PPQ** den Eingang auf **1**, **4** oder **24** Pulse pro Viertelnote einstellen. Für Atomic CLK mit vier Pulsen pro Viertel **4** wählen. Das Display zeigt das gemessene Tempo und die PPQ-Einstellung, beim Anlaufen **Waiting for clock**. Ohne Kabel steht **INT** neben dem internen Tempo. Das Tempo lässt sich per Klick auf **INT** oder über **Internal tempo** im Rechtsklick-Menü einstellen. Der Standardwert ist 120 BPM. Patchport speichert das interne Tempo und die PPQ-Einstellung pro Host im Patch. **RESET** setzt die musikalische Position auf den Taktanfang.

## Poly-Trigger in Noten übersetzen

**Patchport Trigger Notes** ist ein eigenständiges Modul. Verbinde den Poly-Ausgang von Atomic TRG oder SEQ mit **TRIG IN**. Verbinde **GATE OUT** und **V/OCT OUT** mit den entsprechenden Eingängen des Patchport-Hosts.

Die ersten drei Kanäle stehen auf **C1 (MIDI 36)**, **D1 (38)** und **F♯1 (42)**. Die Bezeichnung folgt Groove Agent. Die übrigen Kanäle starten auf **Off**. Klicke auf ein Notenfeld und gib einen Notennamen wie `F#1` oder eine MIDI-Nummer ein. Ziehen am Feld ändert die Note in Halbtonschritten. Beide Ausgänge behalten die Kanalreihenfolge des Eingangs. Die Noten werden im Rack-Patch gespeichert.

## CV auf VST3-Parameter legen

1. VST3 laden und **Map CV** am Panel oder per Rechtsklick öffnen. Oben den Eingang wählen. Unter **Groups** lassen sich die vom VST3 gemeldeten Gruppen und Untergruppen aufklappen. Die Suche filtert den Baum nach Namen, Gruppen und Parameter-IDs und klappt passende Zweige auf. **All parameters** zeigt dieselben Treffer alphabetisch. Bei genau einem Treffer weist Enter den Parameter zu.
2. Für acht weitere Eingänge **Patchport CV In** direkt links neben den Host oder den letzten Sidecar setzen. Jeder Sidecar hat seine eigene Schaltfläche **Map CV**. Pro Host sind bis zu 16 Sidecars in einer lückenlosen Kette möglich.
3. Ein CV-Kabel anschließen. Standardmäßig steuern 0 bis 10 V den gesamten Parameterbereich. Unter **Input range** lassen sich auch −5 bis +5 V oder 0 bis 5 V wählen. Werte außerhalb des Bereichs werden begrenzt. Ein polyphones Kabel steuert den Parameter über seinen ersten Kanal. Mit **Clear mapping** lässt sich die Zuordnung des gewählten Eingangs löschen.

Mit **Hide** lässt sich ein Zweig aus der Gruppenansicht ausblenden. **Show hidden** zeigt die ausgeblendeten Zweige wieder an, **Unhide** blendet einen Zweig dauerhaft ein. Patchport merkt sich die Auswahl pro VST3 im Rack-Benutzerprofil. Die flache Liste **All parameters** enthält weiterhin alle zuweisbaren Parameter.

Host und Sidecar haben dasselbe vertikale Raster. Die Linie am unteren Rand zeigt, welche Sidecars zum Host gehören. Ein Klick auf das Feld rechts neben einer Buchse öffnet direkt deren Zuordnung, auch wenn sie noch leer ist. Lange Parameternamen können zwei Zeilen belegen. Der Tooltip zeigt den vollständigen Namen. Grau kennzeichnet eine gespeicherte Zuordnung, die beim aktuell geladenen VST3 nicht verfügbar ist.

Patchport aktualisiert die Parameter einmal pro Audioblock. Eine aktive CV-Zuordnung hat Vorrang vor Änderungen am VST3-Regler. Nach dem Abziehen des Kabels bleibt der zuletzt gesendete Wert stehen und der Regler lässt sich wieder bedienen. Wenn mehrere gepatchte Eingänge denselben Parameter steuern, gilt der Eingang mit der höheren CV-Nummer im selben Modul. In der Sidecar-Kette hat das weiter vom Host entfernte Modul Vorrang.

## Patch speichern und öffnen

Rack speichert pro Patchport-Instanz den gewählten VST3-Pfad, die Klassen-ID und den Zustand von Prozessor und Editor im Patch. Die CV-Zuordnungen und Spannungsbereiche werden jeweils bei ihrem Host oder Sidecar gespeichert und greifen bei derselben VST3-Klasse. Beim Öffnen gelten weiterhin die konfigurierten VST3-Dateizuordnungen. Das VST3 selbst muss am gespeicherten Pfad oder über eine lokale Zuordnung installiert sein. VST3-Dateien außerhalb der Windows-VST3-Ordner werden automatisch geöffnet, wenn sie auf diesem Rechner bereits über Patchports Dateidialog gewählt wurden.

Beim Öffnen stellt Patchport die gespeicherte Sidecar-Kette links neben dem jeweiligen Host wieder her. Bei älteren Patches zieht eine bisher rechts gespeicherte Kette auf die linke Seite um. Fehlen in einem alten Patch die Nachbar-IDs, erkennt Patchport die Kette anhand der gespeicherten Positionen und der damaligen Panelbreiten.

## Lokale VST3-Dateizuordnungen

`vst3FileOverrides` in `Patchport.json` akzeptiert eine Liste von Einträgen mit `source` (absolute Originaldatei), `sourceVersion` (vierteilige Windows-Dateiversion) und `replacement` (absolute installierte VST3-Datei). Patchport wendet einen Eintrag nur auf die angegebene Originaldatei und Dateiversion an.

## Prozessisolierung

Pro Host-Instanz läuft ein eigener vst-worker.exe. Das Plugin wird nur dort geladen. Windows schließt den Worker beim Ende des Host-Prozesses über ein Job Object. Der Rack-Audio-Thread tauscht vorab reservierte Blöcke mit 128 bis 512 Samples aus und wartet dabei nie auf Plugin-Code. Der Audiovorbuffer beträgt mindestens 512 Samples und richtet sich nach der tatsächlichen Blockgröße der Rack-Engine. Nach dem Laden gibt Patchport dem Plugin eine kurze Startphase, bevor Rack die gepufferten Audiodaten sendet. Bei wiederholten verspäteten Blöcken kann sich der Vorlauf bis zu einer von der Rack-Blockgröße abhängigen Grenze vergrößern. Das Load-VST3-Menü zeigt die Puffergröße und die Zahl der verspäteten Blöcke seit dem Laden an. Für einen verspäteten Block bleibt der Ausgang kurz stumm. Nach einem vollen Puffer setzt der Host die Audioverarbeitung automatisch fort, sobald der Worker aufholt. Sobald der Worker als beendet erkannt wird, schaltet der Host auf Stereo-Durchleitung. Ein blockierter Worker lässt sich über das Kontextmenü entladen.

Die Isolierung fängt Prozessabstürze ab. Der Worker läuft im selben Benutzerkonto und besitzt dessen Datei- und Netzwerkzugriff.

## Build

Die Windows-Version wird in der MSYS2-Shell **MINGW64** mit dem
[VCV Rack SDK 2.6.6 für Windows x64](https://vcvrack.com/downloads/Rack-SDK-2.6.6-win-x64.zip)
gebaut. Das entpackte SDK unter `.deps/Rack-SDK` ablegen. Aus dem
Patchport-Verzeichnis die Werkzeuge installieren, das VST3 SDK mit seinen
Submodulen auschecken und das Paket bauen.

```sh
pacman -S --needed git make jq tar zstd mingw-w64-x86_64-gcc
git clone --branch v3.8.1_build_84 --recurse-submodules https://github.com/steinbergmedia/vst3sdk.git .deps/vst3sdk
make -j4 dist
```

Das Paket `dist/Patchport-<Version>-win-x64.vcvplugin` enthält das Rack-Modul,
den Hilfsprozess und die Lizenzhinweise. Zur Installation das Paket bei
geschlossenem Rack nach `%LOCALAPPDATA%\Rack2\plugins-win-x64` kopieren und
Rack starten. [Manuelle Plugin-Installation](https://vcvrack.com/manual/Installing#Installing-plugins-not-available-on-the-VCV-Library)

## Lizenz

Patchports eigener Code einschließlich des VST3-Hilfsprozesses steht unter der
[GNU General Public License, Version 3 oder später](LICENSE).
Wer eine geänderte Version weitergibt, muss sie gemäß GPL weitergeben und bei
einer Binärveröffentlichung den zugehörigen Quellcode nach Abschnitt 6
bereitstellen. Für einen Download-Release gehört der vollständige Quellcode
des jeweiligen Builds einschließlich der Buildskripte zur selben
Veröffentlichung wie das `.vcvplugin`-Paket.

Die Lizenzhinweise für Steinbergs VST3 SDK, Oxanium, die Signal-Cult-Signets
und die aus Rack geladenen Grafiken stehen in [NOTICE.md](NOTICE.md).

## Technische Referenzen

Carla und Cardinal waren Referenzen für Hosting und Rack-Integration. Die
Ergebnisse des [Quellvergleichs](docs/PROVENANCE.md) sind dokumentiert.
Patchport verwendet die Hosting-Helfer aus dem
[Steinberg VST3 SDK](https://github.com/steinbergmedia/vst3sdk/tree/v3.8.1_build_84).
