# Copper Steps

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Load the patch with the Signal Cult AMP/CONE development build from feature/amp-cone (b3afe93). Choose a stereo output on Rack's built-in Audio 2 for the neutral edition. Start with low monitoring volume.

Press **RUN** once. Score plays four bars at 108 BPM. Listen for the low E, the attack of the saw chords and the decay in the last rest. Press **RST** to return to beat one. The second PatchMaster, **HEAR**, switches the monitor while all paths continue playing. The lit row on **Listen 1–4** shows the active path.

| Row | Button | Signal |
| --- | --- | --- |
| 1 | DRY | Bass and chords from Dry |
| 2 | AMP | Amp only, with its internal load |
| 3 | CONE | Speaker only, driven directly by Dry |
| 4 | BOTH | Power stage and Coupled speaker via the expander |

Keep the gap between the solo modules and the two rightmost panels touching. The two AMP instances and the two CONE instances have independent controls. Apply edits to both copies for comparable settings. **Match 1–4** trims the paths to similar K-weighted RMS for this phrase at 48 kHz (0.570, 0.562, 0.588, 0.526). Readjust after changing drive or output levels. Both output channels carry the same signal.

With the rack focused, use **Shift+1** for transport and listening, **Shift+6** for the score, **Shift+7** for the solo modules and **Shift+8** for the coupled pair.

## Modules

- Signal Cult [Score](https://library.vcvrack.com/SignalCult/Score), AMP and CONE from the development build
- [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster) and [Random Access Switch 8–1](https://library.vcvrack.com/CountModula/RandomAccessSwitch81)
- [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)
- VCV [VCO](https://library.vcvrack.com/Fundamental/VCO), [ADSR](https://library.vcvrack.com/Fundamental/ADSR), [VCA](https://library.vcvrack.com/Fundamental/VCA-1), [Sum](https://library.vcvrack.com/Fundamental/Sum), [Mixer](https://library.vcvrack.com/Fundamental/Mixer) and [8vert](https://library.vcvrack.com/Fundamental/8vert)

From the repository root, run `python audio/tools/amp_cone_compare.py build/copper-steps` with a fresh destination. Share only the Neutral edition. Personal selects the local UR816C.
