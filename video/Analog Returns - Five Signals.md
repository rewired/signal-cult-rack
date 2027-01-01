# Analog Returns — Five Signals

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Video manual](https://docs.signal-cult.works/video/)

Open the patch with the local Signal Cult build supporting analog VEC and DIST inputs. Both rows run silently on load. The five monitors at the right show the original coral disk after XY reconstruction, its grayscale scan, the masked composition, the inner distance contour and the reconstructed RGBA image.

## Try one yellow fader at a time

Restore each [VCV VCA](https://library.vcvrack.com/Fundamental/VCA-1) to 100% before the next experiment. Each analog receiver includes one extra sample of delay for the cable added by the VCA.

| Jump | Experiment | Expected change |
| --- | --- | --- |
| Shift+6 | Lower VEC to 65% | X and Y scale together. The disk shrinks in every branch. |
| Shift+7 | Lower DIST to 30% | Only the amber outline moves inward. Inner edge traces −0.7 V. At 0 V the boundary stays put under positive gain. |
| Shift+8 | Lower IMG to zero | Image luma becomes uniform middle gray. This cable carries brightness multiplied by opacity. |
| Shift+9 | Lower MASK to zero | The mask becomes 50% gray. Rings show through the coral disk in Cutout. |
| Shift+0 | Try Red, Green, Blue and Alpha separately between Separate and Rebuild | The corresponding channel moves towards its midpoint. At zero Alpha gain the disk is half opaque. |
| Shift+1 | HEAR beside After VEC | RUN toggles the listening mix. RST pulses project reset. The scans run continuously. |

The RGBA path uses Signal Cult Split and Join in RGBA mode and four independent 16-channel VCAs. Compare RGBA return with After VEC. The colors agree inside the disk at unity gain. Edges are sampled at 192 × 108. IMAGE and MASK also use 16 channels. DIST uses a 48 × 27 mono scan and VEC uses two coordinates. A bipolar scan maps 0 V to the midpoint, so lowering a color fader can brighten that channel.

## Listening and dependencies

Start at low volume. Assign a device on [Audio 2](https://library.vcvrack.com/Core/AudioInterface2) in the portable copy. [VCA Mix](https://library.vcvrack.com/Fundamental/VCMixer) mixes X from [VCV Split](https://library.vcvrack.com/Fundamental/Split) on fader 1 and DIST on fader 2 to both outputs. [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) controls two [Push](https://library.vcvrack.com/Fundamental/Push) modules. The patch also uses [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).
