# Ringfall

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Device-neutral patch](Ringfall.vcv)

Use the combined Signal Cult Particles development build. Earlier builds with the same version number may lack the four models. Choose stereo outputs 1 and 2 in Audio 2 for the portable patch. Begin at a low monitoring level.

Press RUN on the narrow PLAY strip immediately left of the monitor. Press it again for silence. RST below it restarts the scan, clears the delay memory and resets the clock and sweep. Corrupt makes a fresh probability decision on each incoming clock pulse. Rewinding the scan does not rewind its random sequence.

The moving rings feed two paths. Edge melody reads the clean image and triggers Glass ticks in D minor. Fading copies adds a 312.5 ms first echo and a second tap with cross-channel feedback. Missing beats blanks the picture and interrupts the stereo mix on selected beats at 96 BPM. The image used for scanning stays intact.

Try Imprint Speed at 25% for a denser pattern. Change Dust Matter toward zero for sharper clicks. Raise Decay Mix to hear the returns in isolation. Change Corrupt from Dropout to Repeat to hear slices during the black frames.

| Shortcut | Destination |
| --- | --- |
| Shift+1 | Interrupted rings and PLAY |
| Shift+5 | Rings |
| Shift+6 | Edge melody · Imprint |
| Shift+7 | Glass ticks · Dust |
| Shift+8 | Fading copies · Decay |
| Shift+9 | Missing beats · Corrupt |
| Shift+0 | L + R · Audio 2 |

## Dependencies

- VCV Rack Core Audio 2 and VCV Free [Pulses](https://library.vcvrack.com/Fundamental/Pulses), [Unity](https://library.vcvrack.com/Fundamental/Unity), [LFO](https://library.vcvrack.com/Fundamental/LFO) and [VCA-2](https://library.vcvrack.com/Fundamental/VCA)
- [Clocked](https://library.vcvrack.com/ImpromptuModular/Clocked) and [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster)
- [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)
- Signal Cult [Pattern](https://docs.signal-cult.works/video/#Pattern), [Monitor](https://docs.signal-cult.works/video/#Monitor) and all four Particles modules from this branch.

Run `python particles/demo.py` from the repository root to regenerate separate portable and personal files under `build/demo`. Only the portable copy belongs in this directory.
