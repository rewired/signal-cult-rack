# VEC and DIST — Scope

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

This one-row test needs the Signal Cult build with VEC and DIST voltage scans (local build 6da7de0). Older builds with the same version number can show zero volts. Start at low volume. The portable copy leaves [Audio 2](https://library.vcvrack.com/Core/AudioInterface2) unassigned. Select your audio interface before listening.

## Listen and watch

1. The patch opens with sound off. Both scopes run continuously. Press RUN on HEAR to hear the mix through both outputs. Press again to mute. RST pulses the project clock reset on Format Master. The scans follow the engine sample count and keep running.
2. On [VCA Mix](https://library.vcvrack.com/Fundamental/VCMixer), lower fader 2 to hear the X coordinate alone. Restore 2 and lower 1 to isolate the signed distance scan. Faders 3 and 4 are unused. MIX LVL sets the overall level. The same mix reaches left and right with DC filtering enabled.
3. On Circle (Shape), switch SHAPE from Circle to Star or Triangle. The left [Scope](https://library.vcvrack.com/Fundamental/Scope) plots X against Y from [Split](https://library.vcvrack.com/Fundamental/Split). At radius 0.6 each axis reaches ±3 V for a circle. The rectangular display can make the circle look wider than it is.
4. The right Scope follows DIST on Distance map (Vector Render). Negative samples fall inside the shape, positive samples outside. Move RADIUS and DIST RANGE. Listen for changes in the buzz as more or fewer samples reach the limits. The free-running trace can move across the display. Each scan lasts 27 ms at 48 kHz.

## Navigation

| Shortcut | Destination |
| --- | --- |
| Shift+1 | HEAR · RUN and RST |
| Shift+6 | Circle · shape and radius |
| Shift+7 | VEC · XY |
| Shift+8 | DIST · voltage over time |
| Shift+9 | Listening mix |

The transport uses [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and two [Push](https://library.vcvrack.com/Fundamental/Push) modules. The patch also uses [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto). See the [Signal Cult Video manual](https://docs.signal-cult.works/video/) for Shape, Vector Render and Format Master.
