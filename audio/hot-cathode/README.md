# Hot Cathode — Twin Sweep

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Open the patch with the Signal Cult development build containing Hot Cathode.
Select a stereo device in Audio 2 for the portable version. Start with a low
monitor level. Press RUN once to open the two output VCAs and restart the
11-second sweep. Press RST to restart the modulation. Press RUN again to mute.
The oscillator runs freely. Shift+1 jumps to transport and Shift+6 to Twin sweep.

Sin / Tri feeds a sine to the left triode and a triangle to the right.
Drive 11s sweeps the input gain through the green cable. Reduce Influence
on the DRIVE ring to zero to hold the gain steady. Compare 12 and 24 V
SUPPLY at matched output levels. Unplug IN R for a dual mono comparison.

Use `python demo.py PATH_TO_PLUGIN_CHECKOUT` to build the device-neutral
and personal versions under `build/hot-cathode`. Share only the portable copy.

## Twin Sweep AB

Add `--ab` to the generator command to create both comparison files.
RUN and RST operate as above. Turn A / B below RST fully left for
A - Original or fully right for B - Calibrated. Intermediate positions
blend the two stereo signals with linked linear crossfaders. Both stages
remain active. Shift+1 jumps to transport, Shift+6 to A and Shift+7 to B.

Both receive the same sine, triangle and 11-second sweep. Bias starts at
2.50 V on A and 2.24 V on B. Match BIAS to isolate the circuit change.
There is no automatic loudness compensation. To compare a particular
drive setting, set both DRIVE Influence rings to zero and match LEVEL
by ear. The Circuit menu identifies the transfer used on each panel.

## Twin Sweep — 6P1 vs ECC83

Use `--tubes` to generate the tube comparison with the same RUN, RST
and A / B controls. It opens stopped with B selected. Shift+1 jumps to
transport. Shift+6 selects the view of A (calibrated 6P1 at 12 V).
Shift+7 selects B (ECC83 at 250 V, −1.30 V bias and 100 kΩ load).
Both sections receive the same Sin / Tri pair and Drive 11s modulation.
Turn A / B fully left or right to isolate each type. Intermediate positions
blend both. Adjust LEVEL to match loudness if needed. The GLUE labels
describe the initial patch. Right-click a module and choose Tube type
to change it independently of the label.

## ECC83 Grid AB

Run the same generator with `--grid`. Shift+1 centres RUN, RST and
A / B. Press RUN and turn A / B fully left for the original ECC83
(Shift+6) or fully right for the coupled model (Shift+7, initially
selected). Both use the same Sin / Tri pair, 11 s DRIVE sweep,
250 V, −1.30 V and 100 kΩ. Seed 0 keeps the two model B sections
matched. Watch their grid outputs near the top of the sweep.
RST restarts the modulation. Stop RUN before saving.

## Dependencies

- [Signal Cult](https://docs.signal-cult.works/audio/) development build
- [VCV Free](https://library.vcvrack.com/Fundamental) for Pulses, Unity, LFO, VCA-2, VCO and [Fade](https://library.vcvrack.com/Fundamental/Fade)
- [Audio 2](https://library.vcvrack.com/Core/AudioInterface2)
- [MindMeld PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster)
- [Stoermelder GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)
- [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey)
