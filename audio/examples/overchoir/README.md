# Overchoir · Four currents

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Overchoir manual](https://docs.signal-cult.works/audio/overchoir/#overchoir)

Use the Signal Cult development build containing Overchoir and Score. The patch also needs [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue), [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto), [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [Audio 2](https://library.vcvrack.com/Core/AudioInterface2) and VCV Free modules [VCO](https://library.vcvrack.com/Fundamental/VCO), [Octave](https://library.vcvrack.com/Fundamental/Octave), [Merge](https://library.vcvrack.com/Fundamental/Merge), [VCA](https://library.vcvrack.com/Fundamental/VCA-1), [Push](https://library.vcvrack.com/Fundamental/Push) and [Sum](https://library.vcvrack.com/Fundamental/Sum).

Start with the monitor level low. Check Audio 2 and select a stereo device if empty. Press **RUN** once in PLAY. **RST** below it returns the chords and all four curves to bar one. RUN off silences both outputs. The four-bar loop plays four-note chords at 88 BPM. Each bar starts with two quarter notes and a half note at three different strengths. Each note has its own pitch, excitation, modulation and spectrum.

| Shortcut | Destination |
| --- | --- |
| Shift+1 | PLAY with RUN and RST |
| Shift+6 | Dm7 / Overchoir |
| Shift+7 | Modulation faders |
| Shift+8 | Four chords + four curves / Score |
| Shift+9 | Stereo / Audio 2 |

## Start with one change at a time

1. Pull **Wave**, **Body** and **Time** down to zero. Leave **Hit** up. Change **Oct** for whole octaves. Sweep Tune for fine adjustments, Bend for inharmonic partials and Beat for stereo movement. Keep Out L and Out R at equal levels.
2. Raise Body on Overchoir and sweep Scan. Listen to the moving resonances. Try both sides of Shear, then increase Material and Weave. The grid shows how partials move between the four voices.
3. Raise each modulation fader separately. **Wave** drives Tune, Scan, Shear, Bend and Beat. **Body** drives Body, Material and Weave. **Time** drives Decay, Damp, Memory, Morph and Flow. All three receive the same four independent 0–10 V curves from **4 curves**. At the saved 70% fader setting each reaches 7 V. Drag the centre of an encoder to change the base value and its outer ring to change signed Influence. Tune starts at zero Influence to keep the chord in tune. Try +1% then −1%. The sign at six o'clock shows the saved direction. Right-click the Overchoir panel and enable **Show all CV channels on rings**. The bright dot follows channel 1 and small white dots show channels 2 to 4.
4. **Hit** sets the strength of the four gate pulses scaled by velocity. Try Decay and Damp at different Material settings. Below the 1 V strike threshold a voice stays silent. To compare a drone, disconnect EXCITE at Overchoir while RUN is on. Reconnect Hit OUT to EXCITE for strikes.
5. Turn Time down and set Memory to zero. Set Body high and Scan low. Tap **Cap A**. Change Scan and Material, then tap **Cap B**. Set Memory to 100%. Sweep Morph. For automatic movement set Morph to zero, its Influence to +100% and Time fully up. Move Flow either side of centre to hear the order of the transition. A single slot works alone. RST leaves captures intact. Reloading clears them.
6. **External source** follows the chord. Its audio is deliberately unpatched so you hear the internal engine first. Set Memory to zero, connect SAW to IN with a red cable and allow four seconds for the history to fill. Hold the large **Hold** button while sweeping Scan and Shear. Release to resume writing. Try capturing internal A and external B. Remove the cable from IN to return to the internal spectrum.

Yellow cables carry pitch, green carries modulation, blue carries triggers and gates, and red carries stereo audio. The Oct selector shifts Overchoir independently of External source. The two Sum modules mix each side separately. Leave headroom when changing levels.
