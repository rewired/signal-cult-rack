# Five Islands — Morph All

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Use the combined Signal Cult build with Morph All in SDF to VEC. Five islands contains an embedded SVG. There are no external artwork files. Start with low volume. Choose a device in [Audio 2](https://library.vcvrack.com/Core/AudioInterface2) if none is assigned.

## Play

1. **RUN** starts a sweep and opens the audio. The green control signal and audio return to zero when stopped. **RST** restarts the LFO and the scan phase. The scope continues drawing while muted.
2. With **MORPH on**, the LFO sweeps circle → triangle → square → diamond → star and back in about 5.7 seconds. Turn FREQ on ID sweep to set the speed. Try TRI for equal traversal times or SAW for an abrupt return.
3. Switch **MORPH off** to hear stepped selection. Switch it back on for continuous interpolation. Leave LEVEL at zero for the five original shapes. Raising LEVEL expands the outlines and can merge them. Watch the ID count above LEVEL.
4. Contour voice plays the X coordinate at C3. Patch pitch into V/OCT to play it. The DC filter centers each selected shape, so the XY scope emphasizes the changing contour. Its rectangular display can stretch the image. Hear sets the audio level before both device channels.

## Use Morph All in another patch

Select Morph All on SDF to VEC. Set MIX to zero, its outer Influence ring to +100% and connect a 0–10 V sweep to MIX. For a bipolar ±5 V LFO, set MIX to 50% instead. The full range spans the current list in discovery order. With five contours, 0, 2.5, 5, 7.5 and 10 V land on the five shapes. The display shows the neighboring IDs and progress within that pair. ID A and ID B are ignored in Morph All. With one contour it holds that shape. With none there is no outline. Changes in contour count immediately redistribute the sweep.

## Navigation

| Shortcut | Destination |
| --- | --- |
| Shift+1 | PLAY with RUN, RST and MORPH |
| Shift+6 | Five-way morph |
| Shift+7 | Contour voice |
| Shift+8 | Outline |
| Shift+9 | ID sweep |

## Modules

Signal Cult SVG → Vector Render DIST → SDF to VEC → Scan → [Scope](https://library.vcvrack.com/Fundamental/Scope). The transport uses [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster), two [Push](https://library.vcvrack.com/Fundamental/Push) modules and [Logic](https://library.vcvrack.com/Fundamental/Logic). The [LFO](https://library.vcvrack.com/Fundamental/LFO) drives both ID A and Mix via Move. Move and Hear are [VCAs](https://library.vcvrack.com/Fundamental/VCA-1). Also install [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
