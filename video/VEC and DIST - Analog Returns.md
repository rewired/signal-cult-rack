# VEC and DIST — Analog Returns

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Video manual](https://docs.signal-cult.works/video/)

Use the local Signal Cult build with analog VEC and DIST inputs. The version number 2.3.3 alone does not identify this build. Both pictures run as soon as the patch opens. Leave RUN off for a silent test.

## Try the two yellow faders

1. **Shift+6** centers the upper [VCA](https://library.vcvrack.com/Fundamental/VCA-1), labeled VEC. Lower it from 100% to 65%. Circle sends X and Y as two voltage channels. The VCA scales both before Cyan shape reconstructs the path. The cyan disk shrinks and the amber outline follows. Restore 100%.
2. **Shift+7** centers the lower VCA, labeled DIST. Pull it down to 30%. Only the amber outline shrinks. Inner edge traces the −0.7 V contour of the signed distance field. Lowering the gain moves that contour further inside the disk. At very low gain the contour disappears. Restore 100%.
3. Set LEVEL on Inner edge to 0 V and vary DIST again. Positive gain preserves the zero crossing, so the outline now stays near the disk boundary. Try changing Circle to a star.

Both return inputs use one sample of extra delay for the extra cable through the VCA. The upper monitor shows the first return. The lower monitor shows both stages in series.

## Optional listening

**Shift+1** centers HEAR beside the upper monitor. Start with low volume. Choose a device on [Audio 2](https://library.vcvrack.com/Core/AudioInterface2) in the portable patch. RUN toggles the stereo listening mix. RST pulses Format Master reset. The scans run continuously. On [VCA Mix](https://library.vcvrack.com/Fundamental/VCMixer), fader 1 controls the X signal from [Split](https://library.vcvrack.com/Fundamental/Split) and fader 2 controls the distance signal.

The controls use [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and two [Push](https://library.vcvrack.com/Fundamental/Push) modules. The patch also requires [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
