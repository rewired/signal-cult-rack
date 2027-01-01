# Filter Light — RGB Tides

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Video manual](https://docs.signal-cult.works/video/)

Three self-oscillating [VCV VCFs](https://library.vcvrack.com/Fundamental/VCF) generate the picture. Leave the audio inputs empty. Each HPF feeds both Join in Phase mode at ±5 V and the next filter’s CUT input through a [VCA](https://library.vcvrack.com/Fundamental/VCA-1). Three unipolar sine [LFOs](https://library.vcvrack.com/Fundamental/LFO) move the three VCA gains independently.

## Watch a cycle

Press **Shift+1** to find TIDES. Press RUN, then tap RST and watch the yellow meters for at least 31 seconds. The bands bend and separate as the three paths open and close. A second press of RUN removes the coupling. The filters and LFOs keep running.

| Jump | Destination | Modulation source | LFO period |
| --- | --- | --- | --- |
| Shift+6 | Red light | Blue HPF via B > R | 17 s |
| Shift+7 | Green light | Red HPF via R > G | 23 s |
| Shift+8 | Blue light | Green HPF via G > B | 31 s |
| Shift+9 | RGB mix | Three HPF signals | — |

The first VCA in each pair passes the LFO while RUN is on. Leave R on, G on and B on at 100%. The second VCA sets the maximum coupling, initially 93%. Lower B > R to zero to break the loop, then bring it back. Change Red tide FREQ to hear and see that link swell faster. CUT on each filter sets its modulation depth and polarity.

Hold RST to damp all three filters. The picture settles to mid-gray. The leading edge resets all three LFOs together. The filters start again with independent phases on release.

## Optional listening

The master starts silent. For the portable copy, choose an output on [Audio 2](https://library.vcvrack.com/Core/AudioInterface2). With RUN on, raise MIX LVL very slowly on [VCA Mix](https://library.vcvrack.com/Fundamental/VCMixer). Faders 1–3 mix the same red, green and blue filter signals into both speakers. They do not change the picture.

TIDES uses [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and two [Push](https://library.vcvrack.com/Fundamental/Push) modules. The patch also uses [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
