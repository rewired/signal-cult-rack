# Petal Voice — Vector Motion

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Start with the volume low. Load the combined Signal Cult build with Vector Motion. Choose your stereo device in [Audio 2](https://library.vcvrack.com/Core/AudioInterface2) if needed. The patch contains its own six-petal SVG with twelve anchors.

Press **RUN** once. Watch the outline bend on the XY [Scope](https://library.vcvrack.com/Fundamental/Scope). Scan traces the same contour at C3 (130.81 Hz). The horizontal coordinate feeds the left channel and the vertical coordinate feeds the right. The rectangular scope can stretch the outline. The two audio VCAs set the listening level independently.

- Jitter wave is a 0.25 Hz sine. It controls how far the anchors wander. Turn Wiggle down to hear circular movement alone.
- Orbit wave is a slow triangle with a period of about 9.5 seconds. It controls the orbit radius. Restore Wiggle, then turn Spin down to isolate jitter.
- JITTER HZ and ORBIT HZ set the speed of the underlying motion. Try negative ORBIT HZ to reverse it. Raise HANDLES to bend the curves between anchors.
- Press **RST** to restart both waves, motion and scan phase. Turn **RUN** off to mute both channels and see the original flower. The scope keeps drawing.

## Navigation

| Shortcut | Destination |
| --- | --- |
| Shift+1 | PLAY with RUN and RST |
| Shift+6 | Petal drift |
| Shift+7 | Petal voice |
| Shift+8 | Bloom |
| Shift+9 | Jitter wave |
| Shift+0 | Orbit wave |

## Dependencies

Signal Cult SVG → Vector Motion → Scan. The transport uses [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster), two [Push](https://library.vcvrack.com/Fundamental/Push) modules and [Logic](https://library.vcvrack.com/Fundamental/Logic). Two [LFOs](https://library.vcvrack.com/Fundamental/LFO) feed the modulation [VCAs](https://library.vcvrack.com/Fundamental/VCA-1). Also install [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
