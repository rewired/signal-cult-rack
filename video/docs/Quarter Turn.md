# Quarter Turn

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/) · [Signal Cult Video](https://rewired.github.io/signal-cult-rack/video/) · [Signal Cult Audio](https://rewired.github.io/signal-cult-rack/audio/) · [Download the device-neutral patch](https://github.com/rewired/signal-cult-video-vcv/raw/main/Quarter%20Turn.vcv)

Use Signal Cult Video 0.9.10 or later with **Tile Sampler** and **Video Quantizer**. This demo also uses Drift from Signal Cult Audio. The public file leaves Audio 2 unassigned. Select your stereo output before starting, with the listening volume low.

## Play

Press **Shift+1** with the rack focused. Press **RUN** beside **Result** once. Each quarter note triggers **Kick** and advances **Phase score**. At 120 BPM the eight-beat pattern lasts four seconds. Press RUN again to stop. Tap and release **RST** below RUN before restarting from the first beat. Double-click the monitor picture for fullscreen.

## What to watch

**Pulse 120** sends a quarter-note clock to Kick, Phase score and **Impact**. Phase score changes the phase of **Moving field**. Impact sweeps the field’s spatial frequency briefly on every hit. Noise RATE is zero so the field stays still after the envelope settles. Change the tempo on Pulse 120 to hear and see both parts follow.

**Four levels** samples the grayscale field. Its three outputs control the same 16 × 9 grid in **Quarter turns**. The built-in white wedge points right before rotation.

| Band | LOW → ROT | HIGH → SCL | FULL → Heat map → RGB |
| --- | --- | --- | --- |
| 1 | 0° | 25% | Blue |
| 2 | 90° | 50% | Red |
| 3 | 180° | 75% | Amber |
| 4 | 270° | 100% | Ivory |

## Try STEPS = 8

Press **Shift+7** and change **STEPS from 4 to 8** on the Video Quantizer labeled **Four levels**. Watch for diagonal wedges on the next kick. LOW now gives 45° turns, HIGH gives eight sizes from 12.5% to 100%, and FULL samples eight shades along **Heat map**. The four color stops stay in place. Linear interpolation fills in the new shades.

Switch back to 4, then lower SCALE to zero to compare the directions at a uniform size. For a different rhythm, edit the top row of Phase score. Its external clock advances from the reset position to the second column on the first kick.

## Navigation

| Shortcut | Destination |
| --- | --- |
| Shift+1 | Result and RUN / RST |
| Shift+2 | Pulse 120 · Drift tempo |
| Shift+3 | Kick · drum voice |
| Shift+4 | Bus · output level |
| Shift+5 | Phase score · eight beats |
| Shift+6 | Quarter turns · Tile Sampler |
| Shift+7 | Four levels · Video Quantizer |
| Shift+8 | Moving field · Noise |

## Required Rack modules

- [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [PackOne GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)
- [MindMeld PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and [Vult Trummor²](https://library.vcvrack.com/VultModulesFree/Trummor2)
- [VCV SEQ 3](https://library.vcvrack.com/Fundamental/SEQ3), [ADSR](https://library.vcvrack.com/Fundamental/ADSR), [VCA](https://library.vcvrack.com/Fundamental/VCA-1) and [Audio 2](https://library.vcvrack.com/Core/AudioInterface2)

The cable key lists all eight Signal Cult colors. Enable patch palette loading in Inklen if your local preferences override the embedded palette.
