# Cellular Current

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/) · [Signal Cult Video](https://rewired.github.io/signal-cult-rack/video/) · [Signal Cult Audio](https://rewired.github.io/signal-cult-rack/audio/) · [Device-neutral patch](https://github.com/rewired/signal-cult-video-vcv/raw/v0.9.11/Cellular%20Current.vcv)

Use Signal Cult Video 0.9.11 or later for **Reaction Diffusion** and **Flow Field**. You also need Drift from Signal Cult Audio. In the device-neutral patch, select your stereo output in Audio 2 and start with the volume low.

## Play

Focus the rack, press **Shift+1** and click **RUN** once beside **Result**. Every half second the kick hits, fresh material enters the simulation and the triangles swell. Let it run for eight beats. Compare the growing spots on **Culture** (Shift+0) with the triangles tracing their edges on **Result** (Shift+1). Double-click the picture for fullscreen.

Press RUN again to stop the clock and pause growth. Let the size envelope settle. Tap and release **RST** below RUN to reseed the simulation and reset the clock before restarting.

## Follow the current

**Pulse 120** sends the same quarter-note pulse to **Kick**, the injection trigger on **Bloom** and the **Impact** envelope. Impact modulates SIZE across the whole 48 × 27 grid. The kick passes through **Bus** to both channels of Audio 2.

**Undertow** sends a vortex into the FLOW input of **Bloom**. Turn DRIFT on Bloom through zero to reverse the current. **Trace** reads the growing pattern in Contour mode. MAG scales the triangles locally, while ANGLE goes through **Compass** to ROT on **Shoal**. **Deep sea** maps the growth image to color.

Try **STEPS = 4** on Compass for quarter turns, then switch back to **8** for 45° turns. LOW and a TURN span of 360° give eight distinct directions without repeating the first one. Size and color stay continuous because both paths bypass Compass.

## GOTO shortcuts

| Keys | Destination |
| --- | --- |
| Shift+1 | Result · Monitor beside Beat RUN and RST |
| Shift+2 | Pulse 120 · Drift |
| Shift+3 | Kick · Trummor² |
| Shift+4 | Bus · VCA |
| Shift+5 | Bloom · Reaction Diffusion |
| Shift+6 | Shoal · Tile Sampler |
| Shift+7 | Compass · Video Quantizer |
| Shift+8 | Undertow · Flow Field in Vortex mode |
| Shift+9 | Trace · Flow Field in Contour mode |
| Shift+0 | Culture · Monitor showing raw growth |

## Additional Rack modules

- [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [PackOne GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)
- [MindMeld PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and [Vult Trummor²](https://library.vcvrack.com/VultModulesFree/Trummor2)
- [VCV ADSR](https://library.vcvrack.com/Fundamental/ADSR), [VCA](https://library.vcvrack.com/Fundamental/VCA-1) and [Audio 2](https://library.vcvrack.com/Core/AudioInterface2)
