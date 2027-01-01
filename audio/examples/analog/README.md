# Ember Relay · Analog Suite

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Open the patch](Analog%20Suite%20-%20Ember%20Relay.vcv)

A four-bar bass and glass phrase in D minor meets a three-bar spring pattern. Listen for the spring accents to move against the drums. The two patterns realign after twelve bars, or 30 seconds at 96 BPM.

Use the Signal Cult 2.4.0 build that contains all seven Analog Suite modules, Drift, Tension and Revenant.

## Play

Select stereo outputs 1 and 2 in **1 + 2** for the portable patch. Begin with a low monitor level. With the pointer over the rack, press **Shift+1**, then press **RUN** once. The kick and D bass enter together. Press RUN again to stop and let the tails fade. Tap **RST** below RUN before restarting from the first beat.

## Listening tour

| Shortcut | Destination | What to try |
| --- | --- | --- |
| Shift+1 | RUN and RST | Start the pattern. Listen for a high answering phrase after the first bass attack. |
| Shift+2 | 96 BPM / D minor | Drift tracks 1–3 play drums. Tracks 4 and 5 play bass and bells. Tracks 6 and 7 supply accent and glide gates. Track 8 pings the springs. |
| Shift+3 | Crack | The snare sits between Thump and Dust. Listen for the late extra hit at the end of bar four. |
| Shift+4 | Beat bus | Fade channel 3 to remove the closed hats. Bring it back for the offbeat pulse. |
| Shift+5 | Moving glass | Sweep MORPH from LP2 toward Notch. The confidence of the bell detector changes the blend. In Hollow reed, raise LP PK slowly to sharpen the attack. |
| Shift+6 | Copper bass | Lengthen Tieglide Bass's SLIDE to smear selected notes. Sweep CURVE on Burnished edge (Slew Clip) to change the clipping. |
| Shift+7 | Glass contour | Increase REL on Tieglide CV. The upper pair of oscillators rings longer. MEM also nudges the bass cutoff and the grain window. |
| Shift+8 | Bell detector | Pitch Trace follows the upper voice. Watch ENV move with the notes. Reduce the FREQ ring on Moving glass to remove this motion. |
| Shift+9 | Fifth echoes | Lower MIX on Revenant to isolate the spring return from Silver spring (Tension). Raise MIX and compare a pitch step of +7 with zero. |
| Shift+0 | Kick breathing | Opto Dyn listens to the kick through SIDE. Raise REDUCE and MEMORY to deepen and lengthen the dip in the stereo mix. |

The peach rail labels mark sound sources and mixing. Yellow marks timing and modulation. Each stereo blend takes drums, bass, the spring and grain return, then the direct glass signal on channels 1 through 4. HP LP Matrix precedes Pole Mix 15. Both outputs feed the effects as well as the direct stereo mix.

## Additional modules

- [Audio 2](https://library.vcvrack.com/Core/AudioInterface2), [Pulses](https://library.vcvrack.com/Fundamental/Pulses), [Unity](https://library.vcvrack.com/Fundamental/Unity), [VCO](https://library.vcvrack.com/Fundamental/VCO) and [VC Mixer](https://library.vcvrack.com/Fundamental/VCMixer)
- Autodafe Drum Kit [kick](https://library.vcvrack.com/Autodafe-DrumKit/DrumsKick), [snare](https://library.vcvrack.com/Autodafe-DrumKit/DrumsSnare) and [closed hi-hat](https://library.vcvrack.com/Autodafe-DrumKit/DrumsHiHatClosed)
- [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue), [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto) and [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey)

Run `python ember_relay.py` here to regenerate the portable file. Preserve the sibling Drift example used for transport and utility settings. The optional `--personal` argument accepts a new file path outside the repository.
