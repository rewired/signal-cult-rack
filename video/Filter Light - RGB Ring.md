# Filter Light — RGB Ring

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Video manual](https://docs.signal-cult.works/video/)

Three self-oscillating [VCV VCFs](https://library.vcvrack.com/Fundamental/VCF) generate red, green and blue. Leave their audio inputs open. Each HPF output goes to Join in Phase mode at ±5 V and also modulates the next cutoff at audio rate through a [VCV VCA](https://library.vcvrack.com/Fundamental/VCA-1). The filters run freely on load. The feedback loop starts open and sound is muted.

## Try closing the loop

Press **Shift+1** to locate RING beside the monitor. Press RUN. Each yellow fader starts at 55% and each CUT attenuverter at +14%. Pull B > R to zero, move the red cutoff a little, then raise B > R slowly. Closing the last link lets a change in red feed back into red via green and blue. Try 20% and 100% on all three faders.

| Shortcut | Filter | Incoming modulation |
| --- | --- | --- |
| Shift+6 | Red light | B > R from Blue light |
| Shift+7 | Green light | R > G from Red light |
| Shift+8 | Blue light | G > B from Green light |
| Shift+9 | RGB mix | Three HPF signals feed Join |

Press RUN again to remove all cutoff modulation. Hold RST to suppress resonance on all three filters. The picture settles to mid-gray. Release to restart oscillation with free phases. RST does not synchronize their phases.

## Optional listening

The master starts silent. For the portable copy, choose an output on [Audio 2](https://library.vcvrack.com/Core/AudioInterface2). With RUN on, raise MIX LVL very slowly on [VCA Mix](https://library.vcvrack.com/Fundamental/VCMixer). Faders 1–3 mix the same red, green and blue filter signals into both speakers. They do not change the picture.

RING uses [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and two [Push](https://library.vcvrack.com/Fundamental/Push) modules. The patch also uses [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
