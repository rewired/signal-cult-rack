# Scenes: Stichpunkte fürs Tutorial

Rohmaterial, kein fertiger Text. Stand 23.12.2026.

## Kernidee
- Einstellen, STORE, Pad antippen. Mehr braucht der Anfang nicht.
- Für Musiker: Jeder Songteil bekommt einen Look.
- Für Videokünstler: Jeder Look kann die Musik mitnehmen.

## Mögliche Folgen
1. **Zwei Looks in einer Minute**
   - Pattern → Feedback → Monitor, LEARN, zwei Regler, zwei Pads
   - Danach FADE: erst CUT, dann 2 Sekunden
2. **Blend+ als Bildregie**
   - Acht Quellen, jedes Pad eine andere Mischung
   - Mute, Solo, Mischmodus, Gruppe und Fader sind alle lernbar
   - Fader blenden, Knöpfe und Menüs schalten sofort. Weiche Übergänge also über die Fader bauen
   - Idee: gleiche Ebenen, pro Pad nur anderer Mischmodus (Screen, Difference, Multiply)
   - Idee: Gruppe A läuft weiter, Pads tauschen nur Gruppe B
3. **Die Kick bewegt das Bild, aber nicht überall**
   - Hüllkurve → A IN → A OUT → Zoom
   - REACT im Intro 0 %, im Drop 100 %
4. **Drift und Bild wechseln gemeinsam**
   - Gemeinsame Clock und RST, SCENE → WT, Zuweisung „Scene“, beide auf BAR
   - Pad 9 bis 16: zweiter Look zur selben Musik
5. **Die Musik spielt die Pads**
   - Drift, GATE von Spur 8 (gebündelt) → PADS, GRID auf BEAT
6. **Nach fünf Wochen wieder zurechtfinden**
   - Maus auf dem Pad ruhen lassen, Name, Notiz, Farbe

## Aha-Momente zum Zeigen
- Vorschau über den Reglern, besonders im abgedunkelten Raum
- Licht wandert während der Blende von Pad zu Pad
- Während einer Blende einen Regler festhalten: Die Hand gewinnt

## Stolperfallen, die man ansprechen sollte
- Regler mit Kabel: Die Frage „Add cable to knob“ mit Ja beantworten
- STORE macht das Pad aktiv. Hängt Drift dran, zuerst in Drift speichern
- Nach HOLD in Drift einmal RST
- Mono-Kabel in PADS spielt nur Pad 1
- Erweiterungen umstellen: Scenes bleiben bei ihrer Nummer, nicht beim Modul

## Material
- `Scenes - Probe.vcv` (liegt in `G:\__DEV\vcv\Claude outputs\Scenes`): Pattern, Feedback, Monitor mit vier fertigen Scenes
- Noch zu bauen: „Track to Picture“, „Picture to Track“, ein Blend+-Patch
