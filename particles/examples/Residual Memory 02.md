# Residual Memory 02

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Open the patch](Residual%20Memory%2002.vcv) · [First study](Residual%20Memory%2001.md)

Choose stereo outputs 1 and 2 in **L + R** and start quietly. Press **RUN** beside **Flicker**. Listen through a full 16-second sweep. The low voice and the high reply trade places while the picture chooses a third line. All four voices come from Dust. The two Strange Pact oscillators shape the piece without feeding the stereo mix directly.

## Follow the four voices

| Voice | Listen for | Source |
|---|---|---|
| Body | A rounded low note as the paths meet | COLLIDE strikes PITCH A. TENSION changes the click-to-sine balance. |
| Reply | A brighter, wider answer as they part | ESCAPE strikes PITCH B, transposed up two octaves by Returns row 1 and the second bank of Cues. SYNC changes the tail. |
| Traces | Irregular notes that follow the trails | Moving score scans the clean XY picture in Brightness mode. TRIG, V/OCT and VEL set the onset, D minor pitch and strength. PAN colors the attack. |
| Atmosphere | Fine crackles between the pitched notes | An independent scheduler follows DENS channel A. Slow sweep changes particle duration. |

Try raising Threshold on **Moving score** until only the brightest marks play. Lower it toward 29% to hear smaller traces return. To hear the image line alone, temporarily unplug the first, second and fourth inputs on **both** banks of **Sum L R**. Leave the third input on both sides connected. The mix also drives the feedback, so isolating a voice can change the next phrase.

## Three ways back

1. **Orbit echoes** sends its wet left and right signals through **Returns** rows 2 and 3 into IN A and IN B. Start at zero and bring them back to +32% and −22% for opposite forces. Leave row 1 at +20% to keep the two-octave offset.
2. **Moving score** sends its last horizontal hit position to Bias on **Crossing paths**. Turn Bias Influence down from +26% to zero to disconnect that response. The scan continues to play Traces.
3. **Memory cuts** takes RCL B as its clock. At 16% Chance a recall interrupts the whole stereo mix and the monitor for about 102 ms. EVENT lowers Chaos B during the cut. The scanner reads the picture before the cut and the delay can outlast the silence.

**RUN** gates the output. Stop, tap and release **RST**, then press **RUN** once. Starting also resets the two attractors, scanner phase, slow sweep, four voices and delay. Corrupt has no reset input. Its random stream continues. Live frame timing and the feedback paths can change the next performance.

## Navigation

| Shortcut | Destination |
|---|---|
| Shift+1 | Flicker and RUN/RST |
| Shift+2 | Body |
| Shift+3 | Reply |
| Shift+4 | Sum L R and Returns |
| Shift+5 | Moving score |
| Shift+6 | Crossing paths |
| Shift+7 | Traces |
| Shift+8 | Atmosphere |
| Shift+9 | Orbit echoes |
| Shift+0 | Memory cuts |

## Requirements

Use Rack 2.6.6 with Core Audio 2 and the combined development build containing Strange Pact (Rift), Monitor, Imprint, Dust, Decay and Corrupt. Keep Rack graphics active for live scanning.

- VCV Free [Pulses](https://library.vcvrack.com/Fundamental/Pulses), [Unity](https://library.vcvrack.com/Fundamental/Unity), [LFO](https://library.vcvrack.com/Fundamental/LFO), [8vert](https://library.vcvrack.com/Fundamental/8vert) and [VCA-2](https://library.vcvrack.com/Fundamental/VCA)
- [MindMeld PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster)
- [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [Stoermelder GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [Stoermelder GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)

Run `python particles/residual02.py` from the repository root. The generator writes portable and personal variants under `build/residual02`. Only the portable copy belongs in this folder.
