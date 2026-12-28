# Residual Memory 02 — Tape

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Open the patch](Residual%20Memory%2002%20-%20Tape.vcv) · [Four voices and the image scanner](Residual%20Memory%2002.md)

Select stereo channels 1 and 2 in **L + R** and start quietly. Press **RUN** by **Flicker** once. The display starts in ARM with the record circle lit. The shared RUN gate enables playback. The next measured quarter-note pulse from **120 BPM** starts a single two-bar take. The square output of this second VCV LFO feeds CLK at 2 Hz (one pulse per quarter). RST resets both LFOs. Press the pause pad to pause only the tape and the triangle to resume. Press **Shift+9** to see the tape.

1. Listen to the four Dust voices. **Orbit echoes** feeds the stereo input of **Four-second memory**. The first three taps arrive roughly 240, 480 and 720 ms later. The previous lap joins after four seconds.
2. Wait for REC to switch to PLAY automatically after four seconds. Press the direction arrow to reverse and lower **Speed** to 0.5×. Listen for an eight-second loop an octave lower. Choose Tape and turn **Mix** up to hear the recorded layer and its echoes. To hear just the echo heads, turn **Loop** down too.
3. Light the plus pad for overdubbing before switching recording on again to layer the incoming voices onto the reversed take. Start with low Feedback. **Slow sweep** already changes Wow slightly through the outer Influence ring.

The two waveforms show the stored loop, left above right. The white cursor shows the transport and the yellow, blue and purple lines show heads 1, 2 and 3. Turn **Spacing** to spread them apart. Drag horizontally across the top, middle or bottom third of the waveform to move one head independently. Double-click its row to restore the default position. At 1x the 240 ms interval covers 6% of the four-second tape. At half speed it still covers 6% but takes 480 ms. The three Head knobs independently control levels. Their bars show the current gain. With recording off, set Mix to 100% and Loop to zero to isolate the heads. Start with all three at zero and bring up one at a time. Restore Mix to 44% and Loop to 58% afterward. The echo return to Strange Pact also follows the head levels. Start quietly because the new independent gains can make a multi-head mix louder than earlier builds. For another take, select a division with Length and press Rec. Changing the frequency of **120 BPM** changes the next take. The patch sets one pulse per quarter explicitly. Unplug CLK for free recording, then set Length in seconds. The upper row of pads controls play, record and overdub. The lower row controls direction, home and erase. The three switches to their right start at **Magnetic**, **Heads** and **Irregular**. To compare head losses, turn recording off and alternate Heads and Flat at half speed. Magnetic affects new writes. Compare it with Soft on a fresh take. Increase Wow to make the difference between Cyclic and Irregular easier to hear.

Live now feeds the echo strip from the incoming voices, even after recording. Choose Tape to echo the saved loop or Both for a blend. For clocked echoes, click **Free** under each head name and double-click Spacing for 1×. Try **1/16**, **1/8** and **1/4** for echoes at 125, 250 and 500 ms at 120 BPM. Drag a synced row to step through notes. Choose **Free** again to restore its saved distance. A dot adds half the duration and **T** selects a triplet. A **!** marks the 16-second echo limit.

The stereo mix goes through **Memory cuts** and **Mute**. Only the echo heads feed **Returns** rows 2 and 3. Those signals push the paths of Strange Pact in opposite directions, changing what **Moving score** sees. Turn both return gains to zero to disconnect this feedback. Leave row 1 at +20% for the upper voice.

Stop with **RUN**, tap **RST** and release it before restarting. Reset rewinds without erasing. With recording off, hold the bin icon for one second to clear the tape. Recordings live in RAM and disappear on reload or sample rate changes.

## Navigation

| Shortcut | Destination |
|---|---|
| Shift+1 | Flicker and RUN/RST |
| Shift+2 | Body |
| Shift+3 | Reply |
| Shift+4 | Sum L R and Returns |
| Shift+5 | Moving score |
| Shift+6 | Crossing paths |
| Shift+7 | Traces |
| Shift+8 | Atmosphere |
| Shift+9 | Four-second memory |
| Shift+0 | Memory cuts |

## Requirements

Use Rack 2.6.6 with Core Audio 2 and the combined development build containing Strange Pact (Rift), Monitor, Imprint, Dust, Decay, Tape and Corrupt. Keep Rack graphics active for live scanning.

- VCV Free [Pulses](https://library.vcvrack.com/Fundamental/Pulses), [Unity](https://library.vcvrack.com/Fundamental/Unity), [LFO](https://library.vcvrack.com/Fundamental/LFO), [8vert](https://library.vcvrack.com/Fundamental/8vert) and [VCA-2](https://library.vcvrack.com/Fundamental/VCA)
- [MindMeld PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster)
- [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [Stoermelder GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [Stoermelder GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)

Run `python particles/tape_demo.py` from the repository root to generate both variants under `build/tape-demo`. Only the portable copy belongs in this folder.
