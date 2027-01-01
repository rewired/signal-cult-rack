# Petal Voice — SC-01

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Open the patch with the Signal Cult build containing Vector Motion. Start at low volume. Choose a stereo device in [Audio 2](https://library.vcvrack.com/Core/AudioInterface2) if necessary. Press **RUN** beside Live phosphor to animate the flower and hear it. **RST** restarts both LFOs, the anchor motion and the scan phase, and clears the shader history. Stopping mutes the audio and modulation. Scan keeps drawing the original outline.

## Change the scale

Press **Shift+5** to find Shader Rite. Drag the **center of P1** vertically. The four equal ranges switch instantly. The patch opens on Dotted. You can also patch CV into P1 and set the signed amount with the outer ring.

| P1 | Graticule |
| --- | --- |
| 0% to below 25% | Classic, 10 by 8 divisions |
| 25% to below 50% | Dotted |
| 50% to below 75% | XY crosshair |
| 75% to 100% | Polar with degree marks |

P2 varies grid brightness, down to zero. P3 sets the phosphor decay time constant from 2 to 552 ms. P4 adds glow. Try raising P3 while the petals move, then change P1. Only the trace leaves a trail. Use the diagonal arrow on Live phosphor for a larger view.

## Signal path

Six petals contains the 12-anchor SVG. Jitter wave (sine) and Orbit wave (triangle) modulate Petal drift independently. Lower Wiggle or Spin to isolate the other motion. Petal voice reads X and Y at C3 and sends them to the left and right VCAs, the reference [Scope](https://library.vcvrack.com/Fundamental/Scope) and XY beam. The rectangular reference scope may stretch the figure.

XY beam feeds Shader Rite CH0. Four scales contains a second SVG with four graticules. Scale atlas renders it to CH1. Buffer A holds only beam history. Image selects the graticule and adds the green phosphor and glow. All artwork and shader code are embedded. Keep the default 16:9 canvas for this setup.

## Navigation

| Shortcut | Destination |
| --- | --- |
| Shift+1 | Live phosphor, beside RUN and RST |
| Shift+5 | Shader Rite controls |
| Shift+6 | Petal drift |
| Shift+7 | Petal voice |
| Shift+8 | Bloom reference scope |
| Shift+9 | Jitter wave |
| Shift+0 | Orbit wave |

## Dependencies

In addition to Signal Cult, Audio 2 and Scope, install [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster), [Push](https://library.vcvrack.com/Fundamental/Push), [Logic](https://library.vcvrack.com/Fundamental/Logic), [LFO](https://library.vcvrack.com/Fundamental/LFO), [VCA](https://library.vcvrack.com/Fundamental/VCA-1), [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
