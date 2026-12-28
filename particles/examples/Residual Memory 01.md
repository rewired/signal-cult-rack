# Residual Memory 01

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Open the device-neutral patch](Residual%20Memory%2001.vcv) · [Ringfall](Ringfall.md) · [Red Thread](../../video/Strange%20Pact%20-%20Red%20Thread.md)

Start quietly. Select a stereo device in **L + R** and press **RUN** beside **Broken trails**. A quiet continuous pair of voices stays audible while short bells appear and disappear. The two paths meet at **Dry + FX**. The first input on each side carries the processed bells, the second carries the original pair.

## Play the patch

1. **Entangled pair** runs in D natural minor. A contact triggers **Contact bells** at the current PITCH A target. The two moving lines can also cross without entering the contact radius. Try raising Contact distance from 5% to 10% and listen for changes in spacing.
2. **Edge position** scans the original XY image before the cuts. The last detected horizontal position changes Matter on **Contact bells**. Turn its outer Influence ring to zero to hear a fixed click-to-sine balance. Restore +58% or try a negative value. Density and Order have no effect while TRIG is connected.
3. **Recall hold** stretches RCL A into an envelope. **Worn echoes** stops writing while FREEZE is high. Its read heads keep moving. AGE channel A sets the extra wear at +85% Influence. This holds the current audio history. It cannot retrieve a past recording by location.
4. **Exit cuts** listens to ESCAPE. Each exit starts or restarts a roughly 150 ms dropout and blanks **Broken trails**. Close exits can merge into one gap. Lower Chance or change Dropout to Repeat to hear the difference. The picture still blanks during a repeat.
5. For a second interpretation, replace both the TRIG and V/OCT cables at **Contact bells** with TRIG and V/OCT from **Edge position**. The visible edges now choose the rhythm and notes. Keep the clean IMAGE feed to the scanner.

Switch **RUN** off to stop the pair and mute both channels. Tap and release **RST** while stopped. The next RUN also restarts the pair, scanner phase, bells and delay via **Restart**. Corrupt has no reset jack. Its random stream and a short running cut can survive a restart. The scanner can still read a stationary picture with playback stopped.

## Navigation

| Shortcut | Destination |
|---|---|
| Shift+1 | Broken trails and RUN/RST |
| Shift+2 | Recall hold |
| Shift+3 | Contact bells |
| Shift+4 | Dry + FX |
| Shift+5 | Edge position |
| Shift+6 | Entangled pair |
| Shift+7 | Worn echoes |
| Shift+8 | Exit cuts |
| Shift+9 | Restart |
| Shift+0 | L + R |

## Requirements

Use Rack 2.6.6 and the combined development build containing Strange Pact (Rift), Monitor, Imprint, Dust, Decay and Corrupt. Check the models before opening the patch. Several builds share version 2.2.2. The scanner needs an active graphics context.

- Rack Core Audio 2 and VCV Free [Pulses](https://library.vcvrack.com/Fundamental/Pulses), [Unity](https://library.vcvrack.com/Fundamental/Unity), [ADSR](https://library.vcvrack.com/Fundamental/ADSR) and [VCA-2](https://library.vcvrack.com/Fundamental/VCA)
- [MindMeld PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster)
- [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [Stoermelder GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [Stoermelder GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)

Run `python particles/residual.py` from the repository root to regenerate the two variants under `build/residual`. Only the portable copy belongs in this folder.
