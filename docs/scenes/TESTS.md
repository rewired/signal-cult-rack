# Scenes: offene Punkte

Stand 23.12.2026. Branch `feature/scenes`, Worktree `G:\__DEV\vcv\signal-cult-scenes`, Commit `dc97e6d`.
Unter Windows gebaut und installiert, 50 von 50 Tests bestanden. Nicht gepusht, nicht gemergt.

## Später testen
- [ ] Blend+ lernen: Mute, Solo, Mischmodus und Gruppe erhöhen den Zähler
- [ ] Blend+ umschalten: zwei Pads mit unterschiedlichen Mischungen
- [ ] Blend+ Vorschau: erscheint auch über Knöpfen und Menüs
- [ ] Recorder: Sieht eine Aufnahme mit Scenes genauso aus wie live?
- [ ] Speichertest (ASan) mit dem Stand `dc97e6d` wiederholen

## Danach
- [ ] `main` zusammenführen (war am 23.12. 5 Commits weiter, Konflikte ungeprüft), dann mergen
- [ ] Startpatches: Track to Picture, Picture to Track, Blend+
- [ ] Tutorial, siehe `TUTORIAL.md`

## Geklärt
- Compiler-Warnung `Port.hpp:163 array subscript 16` in `ScenesPads::process`: harmlos, die Stelle wird nie erreicht
