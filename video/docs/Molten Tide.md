# Molten Tide

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/) · [Signal Cult Video](https://rewired.github.io/signal-cult-rack/video/) · [Signal Cult Audio](https://rewired.github.io/signal-cult-rack/audio/) · [Device-neutral patch](https://github.com/rewired/signal-cult-video-vcv/raw/v0.9.12/Molten%20Tide.vcv)

Use Signal Cult Video 0.9.12 or later for **Relief** and Signal Cult Audio for **Drift**. In the device-neutral file select a stereo output on Audio 2. Start with the volume low.

## Play

Focus the rack, press **Shift+1** and click **RUN** once beside Result. Each kick lifts the copper ridges. Watch the highlights travel across them over four bars. Press **Shift+0** to see the raw height map and **Shift+1** to return to the lit surface.

Click RUN again to pause growth and silence the kick. The envelope settles and the light returns to its starting angle. Tap and release **RST** below RUN to reseed the pattern and reset Drift. Press RUN to start again.

## Follow one beat

**Pulse 120** sends a quarter-note pulse every 500 ms to **Kick**, the injection jack on **Culture** and the **Impact** envelope. The kick passes through **Bus** to channels 1 and 2. Impact adds to HEIGHT on **Emboss**. Try turning the HEIGHT ring through zero to negative Influence. Each hit now pushes the surface inward.

**Culture** feeds the **Height** monitor and **Oxide**, which maps growth to teal, copper and gold. **Polish** softens the height map before HGT to smooth reflections. **Patina** sends Noise to RGH so different parts of the surface reflect light differently.

RUN triggers **Cue** to reset the sine wave on **Orbit** and opens **Sun**, the VCA carrying the light modulation to AZIMUTH. Orbit runs at 0.125 Hz, one sweep out and back every eight seconds. At 120 BPM this takes 16 beats. If you change tempo, set Orbit in Hz to BPM divided by 960 to keep the four-bar sweep. The kick, injection and height envelope always share the same beat.

## GOTO shortcuts

| Keys | Destination |
|---|---|
| Shift+1 | Result · Monitor beside Beat RUN and RST |
| Shift+2 | Pulse 120 · Drift |
| Shift+3 | Kick · Trummor² |
| Shift+4 | Bus · audio VCA |
| Shift+5 | Culture · Reaction Diffusion |
| Shift+6 | Emboss · Relief |
| Shift+7 | Orbit · LFO |
| Shift+8 | Oxide · Color Ramp |
| Shift+9 | Patina · Noise |
| Shift+0 | Height · raw growth monitor |

## Additional Rack modules

- [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [PackOne GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)
- [MindMeld PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and [Vult Trummor²](https://library.vcvrack.com/VultModulesFree/Trummor2)
- [VCV Push](https://library.vcvrack.com/Fundamental/Push), [LFO](https://library.vcvrack.com/Fundamental/LFO), [ADSR](https://library.vcvrack.com/Fundamental/ADSR), [VCA](https://library.vcvrack.com/Fundamental/VCA-1) and [Audio 2](https://library.vcvrack.com/Core/AudioInterface2)
