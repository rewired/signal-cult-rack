# Play a contour with Scan

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Use the build containing [Scan](https://docs.signal-cult.works/video/#Scan). Start with your level down and choose a device on [Audio 2](https://library.vcvrack.com/Core/AudioInterface2). The file opens muted.

1. Press RUN on HEAR to open [Listen](https://library.vcvrack.com/Fundamental/VCMixer). Press again to mute. RST resets the project clock and hard-syncs the voice. The oscillator and both [scopes](https://library.vcvrack.com/Fundamental/Scope) run continuously.
2. On Contour voice, turn Mix fully left for the X coordinate. The XY trace shows Circle. Change the shape to Star and hear the extra harmonics. Turn Mix fully right for a horizontal slice of Distance map. Move Position and watch the right scope. Circular can be almost silent with a centered circle.
3. At 0 V the scan repeats at middle C. Turn channel 1 of [Pitch 1](https://library.vcvrack.com/Fundamental/8vert) to +1 V for the octave above, or replace its yellow lead with a keyboard’s pitch output. Each semitone is 1/12 V. To articulate individual notes, use an envelope and VCA after Scan.

## Navigation

| Shortcut | Destination |
| --- | --- |
| Shift+1 | HEAR · RUN and RST |
| Shift+6 | Contour voice · tuning and path |
| Shift+7 | VEC · XY |
| Shift+8 | DIST · voltage over time |
| Shift+9 | Listening mix |

The transport uses [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and two [Push](https://library.vcvrack.com/Fundamental/Push) modules. The patch also uses [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto). See the [Signal Cult Video manual](https://docs.signal-cult.works/video/) for Shape, Vector Render and Format Master.
