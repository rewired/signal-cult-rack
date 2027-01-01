# Three Islands — Round Trip

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Open this patch with the local Signal Cult build that includes SDF to VEC and Scan (636582a). Three islands contains its own SVG. Start with low volume and select your interface in [Audio 2](https://library.vcvrack.com/Core/AudioInterface2) if necessary.

## Play

Press RUN on PLAY. With MORPH lit, watch Outline trace a circle, triangle, star, triangle and circle in one LFO cycle. Contour voice plays the X coordinate at C3. Patch pitch CV into its V/OCT input to play notes. Hear adjusts both audio channels. RUN also mutes and returns the selection to the circle. RST restarts the sweep and scan phase.

Turn MORPH off for discrete selection. Turn it back on for continuous interpolation. Leave ID B at 0.5 and LEVEL at 0 for the three original shapes. Raising LEVEL expands the outlines. If islands merge, the ID list changes. The XY scope can stretch the image.

## Try three rhythms

On ID sweep, move the green cable from SIN to TRI or SAW. Keep the unipolar offset on. SIN eases through the endpoints, TRI moves at constant speed between turns, and SAW jumps back once per cycle. Set the period with FREQ. The default cycle lasts about 5.66 seconds. With MORPH off the thresholds are 2.5 and 7.5 V.

## Follow the green cables

Move gates the 0–10 V sweep. Flip inverts it. Halfway compares the sweep with its complement at 10 V minus the sweep. Fold doubles the smaller value, so MIX reaches 100% at 5 V and falls to 0% at either extreme. Path switches ID A from the raw voltage to the comparator gate when MORPH is on. This swaps the outer shape exactly where the triangle on B takes over. The patch assumes three separate contours.

## Navigation

| Shortcut | Destination |
| --- | --- |
| Shift+1 | PLAY with RUN, RST and MORPH |
| Shift+6 | ID or blend |
| Shift+7 | Contour voice |
| Shift+8 | Outline |
| Shift+9 | ID sweep |

## Modules

Signal Cult SVG → Vector Render DIST → SDF to VEC → Scan → [Scope](https://library.vcvrack.com/Fundamental/Scope). Install [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster), [Push](https://library.vcvrack.com/Fundamental/Push), [Logic](https://library.vcvrack.com/Fundamental/Logic), [LFO](https://library.vcvrack.com/Fundamental/LFO), [VCA](https://library.vcvrack.com/Fundamental/VCA-1), [CV Mix](https://library.vcvrack.com/Fundamental/CVMix), [Compare](https://library.vcvrack.com/Fundamental/Compare), [Fade](https://library.vcvrack.com/Fundamental/Fade), [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
