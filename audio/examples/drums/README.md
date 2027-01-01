# Nine Lives · Drum Voices

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Open the portable patch](Drum%20Voices%20-%20Nine%20Lives.vcv) · [Audio manual](https://docs.signal-cult.works/audio/)

A four-bar broken beat at 112 BPM plays all nine drum models. Listen for a quiet Short kick between Deep and Punch in the opening bar, then the Tight snare ghosts and the last bar's fill. The hats swing by 9% of a sixteenth on alternate steps. The kick stays dry. The snare and hats feed opposite sides of a short spring reverb.

Use the Signal Cult 2.4.0 build containing DV Kick, DV Snare, DV Hats, Drift and Tension. The portable copy has no audio device selected. Choose stereo outputs on [Audio 2](https://library.vcvrack.com/Core/AudioInterface2) and start with a low monitoring level. Press **Shift+1**, then **RUN** once on NINE. Press RUN again to pause and tap RST to rewind before restarting.

## Play the kit

The yellow V/OCT cables select models. Each MODEL center is in the middle and its Influence ring is at +100%. Each voice reads its CV on the trigger edge. The underline previews the next model and the accented name records the last strike. The green VEL cables carry independent dynamics.

| Drift track | −4 V | 0 V | +4 V |
| --- | --- | --- | --- |
| 1 · Low skips | Short | Deep | Punch |
| 2 · Backbeat | Tight | Body | Crack |
| 3 · Swing + air | Thin | Metal | Grain |

Tracks 1 and 2 also supply their own gates. Track 3 holds the model and velocity for every hat strike. Tracks 4 and 5 fire CLOSE and OPEN respectively. For a new open hit, add a note to tracks 3 and 5 at the same step and clear that step on track 4.

To hear the difference, double-click the outer MODEL ring on each voice. You now hear Deep, Body and Metal throughout the same pattern. Restore +100% or reload. Try −100% on just the kick to exchange Short and Punch. Keep the center still. Fader 4 on each [VCA Mix](https://library.vcvrack.com/Fundamental/VCMixer) controls the spring return.

## Navigation

| Shortcut | Destination |
| --- | --- |
| Shift+1 | NINE · RUN and RST |
| Shift+2 | 112 BPM / 4 bars · Drift |
| Shift+3 | Backbeat · center of all three voices |
| Shift+4 | Dry + room R · stereo bus |
| Shift+6 | Low skips · DV Kick |
| Shift+7 | Swing + air · DV Hats |
| Shift+8 | Room tail · Tension |

Also required are [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster), [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).

Run `python nine_lives.py` to rebuild the portable file. Use `--personal PATH` for a new UR816C copy outside the repository. Existing personal files are protected.
