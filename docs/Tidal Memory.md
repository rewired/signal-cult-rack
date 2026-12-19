# Tidal Memory

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-vcv/) · [Signal Cult Video](https://rewired.github.io/signal-cult-video-vcv/) · [Signal Cult Audio](https://rewired.github.io/signal-cult-audio-vcv/) · [Device-neutral patch](../Tidal%20Memory.vcv)

Use a Signal Cult Video build with **Islands** and Signal Cult Audio with **Drift**. The public Video 0.9.12 package predates Islands. In the device-neutral file select your stereo output in Audio 2 and start with the volume low.

## Play

Focus the rack, press **Shift+1** and click **RUN** beside Result. Each kick lifts the islands together. Their colors change at different times. Let the history fill, then compare **Atlas** on Shift+0 with **Result** on Shift+1. Atlas shows the original region colors before hue modulation, delay and lighting.

Click RUN again to pause growth, freeze the history and silence the kick. The envelope settles and the light returns home. Tap and release **RST** below RUN to reset Drift, reseed the pattern, clear the tracking history and reset the delay through **Clr**. Press RUN to restart.

## Follow one beat

**Pulse 120** sends a quarter-note pulse every 500 ms to **Kick**, the injection input on **Lagoon** and the **Impact** envelope. The kick passes through **Bus** to channels 1 and 2. Impact raises HEIGHT on **Facets** and shifts HUE on **Prism**.

**Archipelago** segments the growth from Lagoon. TRACK keeps IDs by overlap. COLOR goes to Atlas and Prism. **Echo** stores the changing colors at half resolution and uses RAND to select a different point in its 20-frame history for each island. MIX blends 78% delayed color with 22% live color. The delay is measured in rendered frames, so its duration depends on the video frame rate.

GRAD passes through **Polish** into HGT on Facets. SIZE controls local roughness. **Cue** resets **Orbit** at each start and opens **Sun**, the VCA carrying the light sweep to AZIMUTH. Orbit runs at 0.125 Hz, one cycle every four bars at 120 BPM. If you change tempo, set the LFO frequency in Hz to BPM divided by 960 for a four-bar cycle.

## Hear the beat and watch the delay

Press **Shift+7** and turn DEPTH from +100% to zero. With TIME at zero, the color pulses now coincide with the kick. Return DEPTH to +100% to spread them apart. On **Shift+6**, turn SPREAD from 180° to zero to align the slopes. Change SEED to redistribute colors and delays without changing the mask.

## GOTO shortcuts

| Keys | Destination |
|---|---|
| Shift+1 | Result · Monitor beside Beat RUN and RST |
| Shift+2 | Pulse 120 · Drift |
| Shift+3 | Kick · Trummor² |
| Shift+4 | Bus · audio VCA |
| Shift+5 | Lagoon · Reaction Diffusion |
| Shift+6 | Archipelago · Islands |
| Shift+7 | Echo · Time Field |
| Shift+8 | Facets · Relief |
| Shift+9 | Prism · Grade |
| Shift+0 | Atlas · original island colors |

## Additional Rack modules

- [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [PackOne GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)
- [MindMeld PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and [Vult Trummor²](https://library.vcvrack.com/VultModulesFree/Trummor2)
- [VCV Push](https://library.vcvrack.com/Fundamental/Push), [LFO](https://library.vcvrack.com/Fundamental/LFO), [ADSR](https://library.vcvrack.com/Fundamental/ADSR), [VCA](https://library.vcvrack.com/Fundamental/VCA-1) and [Audio 2](https://library.vcvrack.com/Core/AudioInterface2)
