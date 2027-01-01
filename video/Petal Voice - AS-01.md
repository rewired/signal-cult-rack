# Petal Voice — AS-01

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Start at low volume. Use a combined Signal Cult build with AS-01. Select a stereo device in [Audio 2](https://library.vcvrack.com/Core/AudioInterface2) if necessary. Press **RUN** beside Live phosphor to animate a six-petal flower and hear the same X and Y coordinates in stereo. **RST** restarts the motion, all three LFOs and scan phase and clears the previous trace. Stop to mute the output and return to the original outline after the trail fades.

## Sweep the graticules

**Grid sweep** sends a unipolar 0–10 V triangle through **Step** to the selector above the AS-01 preview. One cycle takes eight seconds. RUN opens Step and RST restarts the triangle. With Skip Off enabled, watch Classic → Dotted → XY → Polar and back. The phosphor continues fading across switches. The GRID knob still adjusts brightness.

Press **Shift+5**. The selector shows the active graticule. Open it or drag the center of the adjacent knob to set the base. Drag its outer ring for signed CV influence. Set Influence to zero for manual selection. The patch starts with the base at Off and Influence at +100%. Toggle Skip Off to Include Off to add a grid-free interval.

| Range | Off | Classic | Dotted | XY | Polar |
| --- | --- | --- | --- | --- | --- |
| Include Off | 0–2 V | 2–4 V | 4–6 V | 6–8 V | 8–10 V |
| Skip Off | — | 0–2.5 V | 2.5–5 V | 5–7.5 V | 7.5–10 V |

The table assumes the initial base and influence. Each boundary has a ±30 mV hysteresis band at full influence. For the reverse sweep, choose Polar as the base and −100% influence. Skip Off applies only when patched with nonzero influence.

## Try the phosphor

1. **Shift+5** centers Mint to ice. Use Single or Two colors to the right of Skip Off.
2. Set graticule Influence to zero and choose Polar. Turn DECAY up to 0.6 s. The moving mint trace leaves an ice-blue trail. DECAY is the time to about 37% intensity, adjustable from 0 to 3 s. Try Single to keep the beam tint throughout the fade.
3. Open Beam, Trail or Grid using the palette menus. Choose a preset or enter a six-digit RGB hex value. Try an amber beam and a red trail. The Grid knob changes the brightness of the stationary marks.
4. Press **Shift+1**. Open Live phosphor in a larger window to inspect the graduation marks. The reference [Scope](https://library.vcvrack.com/Fundamental/Scope) has a different screen aspect and may stretch the figure.

## Signal path

Six petals contains the 12-anchor SVG. Jitter wave (sine) and Orbit wave (triangle) modulate Petal drift independently. Lower Wiggle or Spin to isolate the other motion. Petal voice reads X and Y at C3 and sends both signals to Mint to ice, the reference scope and the left and right VCAs. No shader file or external artwork is required.

Mint to ice expects X and Y at ±5 V. Leave Z open for full intensity or patch 0–10 V for beam blanking and modulation. VIDEO accepts an additional bright trace on black. Set SIZE to 0.5 and both gains to 1 for native video scale. FOCUS sets XY line sharpness. BLOOM spreads light around the trace. BRIGHTNESS adjusts beam intensity. Drag the center of any knob vertically for its base and the outer ring for signed CV influence.

The VIDEO output includes the scale. TRACE carries the colored trail alone. GRID carries the scale alone. MASK gives a monochrome trace without the halo. RESET clears the stored trail on a rising edge. A live signal immediately draws again.

## Navigation

| Shortcut | Destination |
| --- | --- |
| Shift+1 | Live phosphor beside RUN and RST |
| Shift+2 | Grid sweep |
| Shift+5 | Mint to ice |
| Shift+6 | Petal drift |
| Shift+7 | Petal voice |
| Shift+8 | Bloom reference scope |
| Shift+9 | Jitter wave |
| Shift+0 | Orbit wave |

## Dependencies

In addition to Signal Cult, Audio 2 and Scope, install [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster), [Push](https://library.vcvrack.com/Fundamental/Push), [Logic](https://library.vcvrack.com/Fundamental/Logic), [LFO](https://library.vcvrack.com/Fundamental/LFO), [VCA](https://library.vcvrack.com/Fundamental/VCA-1), [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
