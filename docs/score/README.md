# Signal Cult Score · WIP (in Entwicklung)

[Signal Cult für VCV Rack](https://docs.signal-cult.works/) · [Ausführliches Konzept und Sprachentwurf](SCORE.md) · [Entwicklungsplan und Testmatrix](PLAN.md)

**Konzeptstand 0.1.** Score ist ab Signal Cult 2.1.1 als eigenständiges Modul enthalten und noch in Entwicklung. Die englischen Dokumente enthalten die technische Spezifikation und die Abnahmekriterien. Dieser Einstieg beschreibt die Idee aus Sicht einer Performance. Das [P4-Studio](P4.md) ergänzt den [P3-Prototyp](P3.md) um einen frei verkabelbaren Graphen, Code und Piano Roll. Öffne im obersten Score **Open Studio**. Das Beispiel Night Study startet mit **Run**. Die folgenden Abschnitte beschreiben auch spätere Ausbaustufen. Siehe die [Recherche zu Herkunft und Schutzrechten](PROVENANCE.md).

## Programme öffnen und speichern

Öffne [Three Inputs.score](Three%20Inputs.score) mit **Open Score** im Studio oder im Kontextmenü. Die drei festen Poly-Eingänge spielen auf A, B und C. Nur F folgt in diesem Beispiel der Auswahl unter SOURCE. Dafür muss score out direkt rechts sitzen. Poly 2 und 3 liegen auf score in direkt links.

Übernimm den Entwurf mit **Apply** oder verwirf ihn mit **Revert**. **Save Score As** speichert das Programm als UTF-8-Text. Speichere den Rack-Patch zusätzlich für Kabel, Regler und Aufnahme. Beachte bei älteren Programmen die [geänderten Adressen](../../CHANGELOG.md#unreleased).

## Spiel einen Akkord, die Maschine folgt

Öffne einen der vier Patches [Voltage](Keynote%20-%20Voltage.vcv), [Body](Keynote%20-%20Body.vcv), [Horizon](Keynote%20-%20Horizon.vcv) oder [Smoke](Keynote%20-%20Smoke.vcv) mit dem P7-Build. Wähle in **MIDI to CV** dein Keyboard und drücke **RUN**. Drums, Bass und Lead spielen zunächst eine geschriebene Folge. Halte einen Akkord, dann ziehen alle Stimmen mit dem nächsten Anschlag nach und bleiben dort.

Der Rhythmus steht als OMN im Code, die Töne kommen aus deiner Hand. **M1** regelt, wie weit sich die Phrase vom Original entfernt. Im Studio findest du unter **Examples** acht Startpunkte. [Zur Anleitung mit allen neuen Bausteinen](P7.md).

## Drei Scores, Drift und Video

Öffne [Tide](Tide.vcv) im P6-Testprofil. Drücke **RUN** links am Monitor. Links hörst du Akkorde, rechts den Bass. Das Bild verändert sich im Takt. Nach zwölf Sekunden beginnt der Ablauf von vorn.

Dreh jeweils nur einen der drei kleinen Regler nach unten. Ein Doppelklick stellt ihn wieder zurück.

- **Director · Energy** bestimmt, wie laut die Akkorde werden und wie dicht die Streifen im Bild stehen.
- **Music · Volume** macht nur die Akkorde leiser. Der Bass bleibt gleich.
- **Image · Light** lässt die Streifen verschwinden. Die Musik läuft unverändert weiter.

Für einen Neustart halte mit **RUN** an, tippe **RST** und drücke wieder **RUN**. Mit **Umschalt+1** kommst du zum Monitor zurück. [Zur Anleitung und den weiteren Tastenkürzeln](P6.md).

## Score und Drift ausprobieren

Öffne [Crossing](P5.md) mit dem lokalen P5-Build und benutze die beiden Knöpfe ganz links. Mit **RUN** hörst du die Melodie links. Drücke noch einmal **RUN** zum Anhalten. Rechtsklick auf den Schriftzug **Score**, dann **Send to Drift → Track 1**. Drücke kurz **RST**, dann **RUN**. Jetzt hörst du die Melodie auf beiden Seiten. Klicke in Drift auf **EDIT** und setze in der ersten Spalte einen Punkt auf eine andere Höhe. Nur rechts ändert sich der Ton.

## Ein Akkord, drei Scores

Du spielst D, F und A gleichzeitig. Du lässt das F nach einer Achtel los, das A nach einer Viertel und das D nach einer Halben. Der erste Score sieht drei einzelne Stimmen. Er weiß, wie stark du jede angeschlagen hast und wie lange sie geklungen hat. Mit **Keep** behältst du diese konkrete Aufnahme als Motiv.

| Instanz | Was sie empfängt | Was sie daraus macht |
|---|---|---|
| Director | Polyphone Tonhöhen, Gates und Anschlagstärken | Behält das Motiv, verfolgt die gehaltenen Töne und gibt den zeitlichen Verlauf des Stücks vor. |
| Music | Motiv und Spannungsverlauf | Legt die tiefste Stimme eine Oktave nach unten und beantwortet sie mit der umgekehrten Oberstimme. Spielt direkt einen Synth oder übergibt passende Patterns an Drift. |
| Image | Gehaltene Töne, Spannung und Abschnitt | Blendet mit jedem losgelassenen Ton eine Ebene in Blend+ weiter aus. Ein Abschnittswechsel kann einen ausgewählten Effekt zurücksetzen. |

Sobald du alle Tasten loslässt, verschwindet die Bildebene. Die Musik kann mit der gespeicherten Phrase weiterarbeiten. Soll auch das Bild die Phrase wiederholen, verbindest du Image mit der Wiedergabe des Motivs. Diese eine Verbindung entscheidet, ob das Bild deiner Hand oder der Komposition folgt.

Alle drei Instanzen verwenden denselben Modultyp. Du kannst einzelne Aufgaben zusammenlegen, einen zweiten musikalischen Zweig ergänzen oder die Bildkomposition austauschen. Auch eine Rückkopplung ist denkbar. Image speichert zum Beispiel die mittlere Bewegung eines Abschnitts und übergibt den Wert zu Beginn des nächsten Abschnitts an Music. Der explizite Speicher verhindert eine Endlosschleife innerhalb desselben Zeitschritts.

## Das Rack im Rack

Auf dem Panel bleiben die Dinge, die du beim Spielen brauchst. Im großen Editor baust du das Instrument, das auf deine Eingaben reagiert.

- **Patch** verbindet kleine Bausteine. Aus Poly In → Held → Count → Divide → Clamp → CV Out wird ein Regler für die Bildmischung. Mehrere Bausteine lassen sich mit eigenen Anschlüssen als wiederverwendbare Gruppe speichern.
- **Code** zeigt dieselben Verbindungen als Text. Ein Transpositionswert lässt sich am Baustein oder im Ausdruck ändern. Bei einem Tippfehler spielt die letzte gültige Fassung weiter.
- **Timeline** ordnet Abschnitte, Motive, Übergänge und Kurven über das ganze Stück an.
- **Notation** zeigt einzelne Stimmen, Pausen, Anschlagstärken und Überlappungen zunächst als Piano Roll. Bei einer generierten Note kannst du zur erzeugenden Regel springen oder eine editierbare Kopie behalten.
- **Performance** legt ausgewählte Größen auf acht vorgeschlagene Makros. Ein LFO könnte die harmonische Spannung verändern, während du am Regler die Grundspannung und am Ring den Einfluss des LFO einstellst.

## Eine Sprache für beide Arbeitsweisen

Im ersten Beispiel beschreibt die Zeichenkette innerhalb von `omn` einen Takt in Opusmodus-Notation. Die umgebenden Ausdrücke gehören zum geplanten Score-Sprachumfang.

```lisp
(score "Answer"
  (meter 4 4)
  (tempo 120)
  (seed 1984)
  (let theme (omn "q d4 mp e f4 a4 q c5 f -q"))
  (let answer (transpose -12 (reverse theme)))
  (out poly A answer))
```

Der Takt endet mit einer Viertelpause. Die Antwort beginnt deshalb mit dieser Pause und spielt danach C4, A3, F3 und D3. Im grafischen Editor stehen dafür vier Bausteine. Die beiden mittleren heißen Reverse und Transpose. Ersetzt du die Quelle durch eine eigene Aufnahme, bleibt die Verarbeitung erhalten.

Für den Austausch mit Opusmodus ist ein klar begrenzter OMN-Import und -Export vorgesehen. Algorithmen in Common Lisp wertet Opusmodus selbst aus. Wenn Noten beim Export gerundet oder auf mehrere Stimmen verteilt werden müssten, zeigt Score das vorab an.

## Was wird verbunden, was bleibt gespeichert?

**Rack-Kabel** verbinden Score mit vorhandenen Instrumenten und Videoeffekten. Der Entwurf sieht bis zu 16 Tonhöhen mit einzelnen Gates und Velocity vor. Ein gemeinsames Gate spielt einen Akkord. Ohne Gate kannst du einen Akkord ausdrücklich per Trigger abtasten. Zwei gleich hohe Töne auf getrennten Kanälen bleiben zwei Stimmen.

**Benannte Verbindungen** reichen vollständige Motive, Akkorde, Kurven und Abschnitte zwischen frei platzierten Scores weiter. Eine Übersicht zeigt Quelle, Ziel, Datentyp und Verzögerung. Ein gemeinsamer Taktgeber hält alle Beteiligten zusammen. Ein zusätzlicher Weg über direkt benachbarte Module bleibt möglich.

**Drift** erhält auf Wunsch eine einmalige Kopie mit Send. Bei Conduct übernimmt Score ausgewählte Spuren vorübergehend. Evolve entwickelt das nächste Material aus dem bisherigen Verlauf. Die Musik fließt überwiegend von Score zu Drift. Zurück kommen bei Bedarf Position, Bereitschaft und Konflikte.

Drift hat acht Spuren mit jeweils bis zu 64 Schritten. Eine lange Partitur kann Score abschnittsweise liefern. Neun gleichzeitige Stimmen passen dagegen nicht auf acht monophone Spuren. Dann zeigt die Vorschau die Möglichkeiten an, etwa einen zweiten Drift, eine bewusst reduzierte Auswahl oder die direkte polyphone Ausgabe. Auch eine gehaltene Note wird vor der Übertragung geprüft. Ein leerer Schritt verlängert sie nicht automatisch.

**Video** erhält zunächst CV und Trigger. So kann Image bereits mit vorhandenen Modulen arbeiten. Direkte Verbindungen für Paletten oder räumliche Daten kommen erst infrage, wenn eine aufgezeichnete Performance auch ohne die ursprünglichen Scores zuverlässig wiedergegeben werden kann.

## Was wir zuerst bauen würden

| Etappe | Hör- oder sichtbares Ergebnis |
|---|---|
| P0–P1 | Einen gespielten Akkord aufnehmen, speichern und mit den ursprünglichen Notenlängen wieder ausgeben. |
| P2–P3 | Drei frei platzierte Scores verbinden. Beim Loslassen der Tasten verschwindet die Bildebene in drei Stufen, während die gespeicherte Musik weiterläuft. |
| P4–P5 | Dieselbe Phrase grafisch und als Text bearbeiten. Eine geeignete Folge an Drift senden und nach Entfernen von Score weiterspielen. |
| P6 | Das gesamte Beispiel speichern, gestoppt neu laden und die aufgezeichnete Bildfolge ohne Score wiedergeben. |
| P7–P9 | Ganze Stücke dirigieren, Variationen entwickeln, erweiterte Videoziele prüfen und die ausgewählten Funktionen für die Veröffentlichung absichern. |

Die wichtigste frühe Entscheidung fällt beim Spielen. Lassen sich die eingehenden Stimmen unmittelbar als musikalisches Material nutzen, und lässt sich jederzeit nachvollziehen, warum ein Ton oder eine Bildänderung entstanden ist? Dafür reicht bereits der erste Versuch mit drei Scores.
