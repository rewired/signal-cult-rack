# Three Islands — Scan

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Use the combined Signal Cult build with SDF to VEC and Scan (local build 636582a). Three islands contains an embedded SVG. There are no external artwork files. Start with low volume. Choose a device in [Audio 2](https://library.vcvrack.com/Core/AudioInterface2) if none is assigned.

## Play

1. **RUN** starts a sweep and opens the audio. The green control signal and audio return to zero when stopped. **RST** restarts the LFO and the scan phase. The scope continues drawing while muted.
2. With **MORPH off**, watch Outline. ID sweep moves through circle, triangle and star, then back. The two thresholds are 2.5 and 7.5 V. A full cycle takes about 5.7 seconds. Turn FREQ on ID sweep to change the speed.
3. Switch **MORPH on**. The same sweep now interpolates the outline between A and B. Start with the circle and star. Turn ID B to 0.5 for circle to triangle, or set A to 0.5 and B to 1 for triangle to star. Read the actual IDs above Level. Return A to 0 for the full three-ID sweep. MORPH controls the mode selector and ID A Influence.
4. Contour voice plays the X coordinate at C3. Patch pitch into V/OCT to play it. The DC filter centers each selected shape, so the XY scope emphasizes the changing contour. Its rectangular display can stretch the image. Hear sets the audio level before both device channels.

## Navigation

| Shortcut | Destination |
| --- | --- |
| Shift+1 | PLAY with RUN, RST and MORPH |
| Shift+6 | ID or blend |
| Shift+7 | Contour voice |
| Shift+8 | Outline |
| Shift+9 | ID sweep |

## Modules

Signal Cult SVG → Vector Render DIST → SDF to VEC → Scan → [Scope](https://library.vcvrack.com/Fundamental/Scope). The transport uses [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster), two [Push](https://library.vcvrack.com/Fundamental/Push) modules and [Logic](https://library.vcvrack.com/Fundamental/Logic). The [LFO](https://library.vcvrack.com/Fundamental/LFO) drives both ID A and Mix via Move. Move and Hear are [VCAs](https://library.vcvrack.com/Fundamental/VCA-1). Also install [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
