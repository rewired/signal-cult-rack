# HP LP Matrix — RGB Tides

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Video manual](https://docs.signal-cult.works/video/)

This experiment requires the Signal Cult 2.4.0 build with HP LP Matrix, Pole Mix 15, Slew Clip and analog video returns. Run at 48 kHz. The portable copy leaves Audio 2 unassigned. The listening mix starts muted.

## Start the picture

Press **Shift+1** for TIDES and the monitors. A fresh load starts at neutral gray. Press RUN once. Its trigger excites all three high-pass filters at full resonance. After that pulse their audio inputs return to 0 V. Their HP outputs keep oscillating, feeding Join in Phase mode and the next filter’s HP FREQ input.

RUN also enables the feedback paths. Switching it off removes the cross-modulation and mutes the listening mix. The carriers keep oscillating. RST aligns the three [LFOs](https://library.vcvrack.com/Fundamental/LFO). The first [VCA](https://library.vcvrack.com/Fundamental/VCA-1) of each pair gates an LFO, the second scales the incoming audio-rate modulation. Watch a full 31 seconds.

| Shortcut | Role | Try |
| --- | --- | --- |
| Shift+6 | Red carrier | Vary the blue-to-red depth, period 17 s |
| Shift+7 | Green carrier | Vary the red-to-green depth, period 23 s |
| Shift+8 | Blue carrier | Vary the green-to-blue depth, period 31 s |
| Shift+9 | Luma filter | Sweep MORPH from LP3 to HP2, then return to 17% |
| Shift+0 | Luma drive | Raise DRIVE from 8% to 75% and compare the edge contrast |

The upper monitor receives the original RGB picture. Below it, Pole Mix 15 and Slew Clip process the same picture as a 16-channel brightness scan. The lower monitor uses Distributed with two extra cable samples. Filter delay and distortion can displace details. Set MIX to zero on each processor to compare. For a color experiment, adjust HP FREQ on a carrier. If a carrier dies after lowering HP PK, restore full resonance and toggle RUN back on.

## Optional listening

The master starts silent. For the portable copy, choose an output on [Audio 2](https://library.vcvrack.com/Core/AudioInterface2). With RUN on, raise MIX LVL very slowly on [VCA Mix](https://library.vcvrack.com/Fundamental/VCMixer). Faders 1–3 mix the same red, green and blue filter signals into both speakers. They do not change the picture.

TIDES uses [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and two [Push](https://library.vcvrack.com/Fundamental/Push) modules. The patch also uses [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
