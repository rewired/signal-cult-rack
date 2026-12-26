# Lightfall

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Device-neutral patch](../examples/Lightfall.vcv)

Use a combined Signal Cult development build containing Pitch Halo and the keyboard orientation fix. The released version number alone does not identify this build. Choose a stereo output on Audio 2 for the device-neutral file. Start at a low monitoring level.

## Play

Press **RUN** once beside **Full light**. The first notes rise from the keyboard. **RST** below RUN restarts Drift and clears the trails. The stereo echoes and reverb decay naturally. Press RUN again to pause the sequence. Press RST while stopped to prepare the first beat.

**Eight bars** plays an original eight-part loop in 4/4 at 88 BPM. Bass notes last nearly a bar. Higher parts answer in half notes, quarters and eighths. The eight voices share one polyphonic instrument. **Odd left** and **Even right** separate alternating voices before **Echo L**, **Echo R** and **Night air**.

## Three experiments

1. **Compare the two screens.** The left monitor shows IMAGE. The right monitor shows VEC through **Clean shapes**. The keyboard, grid, extra glow and sparks only appear on the left. Set STYLE on **Eight trails** (Pitch Halo) to Classic, Neon, Ribbon, Comet, Embers, Crystal, Rain or Radial. Rain falls from the top. Try Hidden instead of Piano and Grid off with Radial.
2. **Freeze or draw.** Start with Ribbon and Trace. In Latch, each attack holds its first modulation values. Live moves the whole held note. Trace leaves earlier bends in place. Press RST after switching for a fresh comparison. Set BEND Influence to zero for straighter lines in Classic, then turn it up to about +12% for stronger movement.
3. **Hear the colour.** Set the colour source to Hue CV to isolate the independent Drift voltages. Turn HUE Influence through zero to a negative value. Velocity still drives loudness, brightness and the spray of sparks. Change the attack of **Bloom** and watch WIDTH and GLOW follow the audible envelope.
4. **Hear the bend.** Keep the cable from **Sway** to BEND connected. Patch the same output to FM on **Glass** and raise the FM amount very slightly from zero. Each voice now bends in time with its own modulation. Return FM to zero to restore the original tuning. This shares the movement source. Pitch Halo itself sends no motion CV back to the oscillator.

Drag a knob centre vertically to change its base. Drag its outer ring vertically to change the signed CV depth. The live dot reports the first channel.

| Eight-channel source | Destination |
| --- | --- |
| Drift, track 8 V/OCT | Pitch, Speed, Glass and the frequency of Sway |
| Drift, track 8 Gate | Gate, Bloom and per-note phase reset for Sway |
| Drift, track 8 VEL | Vel, Burst and the final velocity amplifier |
| Drift, track 8 Drift | Hue |
| Bloom envelope | Width, Glow, Soft edge cutoff and Amp |
| Sway sine and triangle | Bend and Twist |

Keep Drift on **All on 8**. Each channel carries a separate part. The other seven groups of jacks are intentionally empty.

## Navigation

| Shortcut | Destination |
| --- | --- |
| Shift+1 | Full light and RUN/RST |
| Shift+5 | Eight bars, the Drift score |
| Shift+6 | Eight trails, style and CV settings |
| Shift+7 | Sway and Bloom |
| Shift+8 | Notes only, the VEC comparison |
| Shift+9 | Night air and stereo output |

## Required modules

- Signal Cult development build with Drift, Pitch Halo, Vector Render and two Monitors
- [VCV Audio 2](https://library.vcvrack.com/Core/AudioInterface2), [VCO](https://library.vcvrack.com/Fundamental/VCO), [VCF](https://library.vcvrack.com/Fundamental/VCF), [ADSR](https://library.vcvrack.com/Fundamental/ADSR), [VCA](https://library.vcvrack.com/Fundamental/VCA-1), [LFO](https://library.vcvrack.com/Fundamental/LFO), [Split](https://library.vcvrack.com/Fundamental/Split), [VC Mixer](https://library.vcvrack.com/Fundamental/VCMixer), [Delay](https://library.vcvrack.com/Fundamental/Delay) and [Pulses](https://library.vcvrack.com/Fundamental/Pulses)
- [MindMeld PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and [Valley Plateau](https://library.vcvrack.com/Valley/Plateau)
- [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [PackOne GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)

The key contains the Signal Cult palette. Inklen preferences may override it. The generator at [lightfall.py](../tools/lightfall.py) writes a new device-neutral file by default. Use a fresh output path and reserve the personal option for the local studio.
