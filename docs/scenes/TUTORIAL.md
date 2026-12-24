# Scenes · Three ways to change the picture

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Scenes manual](https://docs.signal-cult.works/video/#Scenes)

Start with [Track to Picture](Scenes%20-%20Track%20to%20Picture.vcv), [Picture to Track](Scenes%20-%20Picture%20to%20Track.vcv) or [Blend+](Scenes%20-%20Blend%20Plus.vcv). Each patch opens stopped with four stored looks. The studies are silent. They use Drift’s existing Four Scenes bank for control signals. No pitch output drives an instrument. The two empty VCA channels feed Audio 2 inputs 1 and 2, ready for your own stereo source.

## Before opening a patch

Use the combined Signal Cult build with Scenes, Drift, Pattern, Monitor and Blend+. Install [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue), [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster), [Push](https://library.vcvrack.com/Fundamental/Push) and [VCA-2](https://library.vcvrack.com/Fundamental/VCA). [Audio 2](https://library.vcvrack.com/Core/AudioInterface2) comes with Rack.

Click empty rack space before using these shortcuts.

| Shortcut | Destination |
| --- | --- |
| Shift+1 | Result monitor and RUN/RST |
| Shift+2 | Drift clock and bank |
| Shift+5 | Look cues or Mix cues |
| Shift+6 | Geometry in the first two patches, Layer mix in Blend+ |

RUN starts and stops Drift. RST below it resets Drift and sends a pulse to Scenes through Push. RST realigns the bar counter. To restore the saved starting look, select pad 1 or reload the patch. After using HOLD, release it and press RST once.

## Track to Picture

1. Press RUN. Watch Look cues for ten seconds. The rings give way to stripes, then return.
2. Follow the blue cable from track 8 GATE. Drift groups all eight tracks on that jack. Each rising gate addresses the pad with the same number. If several arrive together, the lowest stored channel wins. A mono cable can only address pad 1.
3. Unplug PADS and tap Grid. With GRID BEAT the change waits for the next pulse. Try NOW, then BAR. A request on the boundary waits for the following boundary.
4. To save your own pair, press LEARN and turn two controls on Geometry. End LEARN. Set FADE to CUT, press STORE, then tap pad 1. Change the controls, set FADE to 2 and repeat on pad 2. Select pad 1 and then pad 2. The second transition takes two beats, or two seconds with CLOCK unplugged.

## Picture to Track

1. Start RUN and press Shift+2. The bank has four populated slots. Return to Look cues with Shift+5.
2. Tap Stripes before the next bar. SCENE sends 1.875 V to WT for slot 2 while the change is queued. Drift’s WT assignment is Scene. Both modules use BAR. Watch the picture change and check slot 2 on Drift.
3. Try pads 3 and 4. To edit a pair, save the Drift slot first. STORE on Scenes immediately makes the stored pad active.
4. To extend this setup, dock Scenes + 8 to the right. Pads 9–16 send the same eight WT voltages again, so two looks can share one bank slot. Moving an expander keeps the stored looks at their original pad numbers.

Drift supplies CLOCK in these small examples. Rack propagates cables one sample at a time. For exact boundary work, feed the same external clock and reset to both modules and choose the pad ahead of the boundary.

## Blend+ as a picture mixer

1. Leave Rings active and hover over Screen. Find the target values on the first two strips of Layer mix. Hovering leaves the current picture unchanged.
2. Start RUN and tap Screen. The first layer leaves solo, the second unmutes and routes to Group A. Its fader rises over two beats. Switches, groups and the blend menu change at the start of the transition.
3. Tap Difference for a cut, then Multiply for a softer change. To make another look, set the two faders and a blend mode, press STORE and choose an empty pad.
4. Right-click a filled pad to give it a name, note and color. A brief hover shows those details and highlights the affected controls. A line connects a displaced value to its control.

## Add a live signal

With a cable on a learned knob, choose **Add cable to knob** to combine the saved setting with modulation. For a different response in each look, patch an envelope through A IN and A OUT to a modulation input. Store one pad with REACT A at 0% and another at 100%. The same envelope now passes only in the second look. During a fade, hold a moving control to take it over.
