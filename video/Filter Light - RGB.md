# Filter Light — RGB

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Video manual](https://docs.signal-cult.works/video/)

Three [VCV VCFs](https://library.vcvrack.com/Fundamental/VCF) generate the picture. Leave all three IN jacks empty. At full resonance each filter oscillates on its own. Its HPF output feeds one color input of Join in Phase mode at ±5 V. Alpha stays open for full opacity. Expect colorful diagonal bands at 48 kHz. The relative phases can change on each load.

## Play

- **Shift+1** brings DRIFT and the monitor into view. The filters are live immediately. RUN enables cutoff modulation and the listening gate. Press again to return to the three base cutoffs. The filters keep oscillating.
- **RST** restarts all three [LFOs](https://library.vcvrack.com/Fundamental/LFO) together. They run freely with periods of 17, 23 and 31 seconds. Reset affects the modulation, leaving the filter phases free.
- **Shift+6**, **Shift+7** and **Shift+8** center Red light, Green light and Blue light. Try lowering the other two yellow [VCA](https://library.vcvrack.com/Fundamental/VCA-1) sliders to isolate one drift. Move its CUTOFF gently and watch the stripe angle. Drop RES to zero and that component settles near mid-level. Restore full resonance to start it again.
- **Shift+9** centers RGB mix. Try Waveform instead of Phase on one Join input, then switch back.

## Optional listening

The master starts silent. For the portable copy, choose an output on [Audio 2](https://library.vcvrack.com/Core/AudioInterface2). With RUN on, raise MIX LVL very slowly on [VCA Mix](https://library.vcvrack.com/Fundamental/VCMixer). Faders 1–3 mix the same red, green and blue filter signals into both speakers. They do not change the picture.

DRIFT uses [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and two [Push](https://library.vcvrack.com/Fundamental/Push) modules. The patch also uses [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
