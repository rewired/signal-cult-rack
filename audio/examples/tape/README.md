# Tape – Saw Test

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Open the patch](Tape%20-%20Saw%20Test.vcv)

Select a stereo output in **L + R** and start with the volume low. Press **RUN** on PatchMaster. **120 BPM** alternates two pitches a fifth apart with a rest after each. **Saw** feeds **Level**, shaped by **Short notes**. The same sequencer clocks **Three echoes**. The mono source feeds both channels.

Tape waits for the clock, records one bar and switches to playback. At 120 BPM the dry note is followed by yellow at 125 ms (1/16), blue at 250 ms (1/8) and purple at 500 ms (1/4). Feedback, Wow and Loop start at zero. Mix starts at 50%.

1. Turn all three head levels down. Raise one at a time to hear each echo.
2. Change blue to a dotted eighth for a 375 ms delay. Turn Mix fully clockwise to hear just the heads.
3. To hear changes to the notes or recording stage on tape, press REC for another pass. Return Mix to 50% to compare with the live saw.

Use the same **RUN** button to stop. Tap **RST** below it to rewind. Leave the sequencer's own Run button alone so the two transports stay together.

| Shortcut | Destination |
| --- | --- |
| Shift+1 | RUN and RST |
| Shift+2 | Four steps at 120 BPM |
| Shift+3 | Saw |
| Shift+9 | Three echoes |

Use the Signal Cult development build with Tape, Rack Core Audio 2, VCV Free [Pulses](https://library.vcvrack.com/Fundamental/Pulses), [SEQ 3](https://library.vcvrack.com/Fundamental/SEQ3), [VCO](https://library.vcvrack.com/Fundamental/VCO), [ADSR](https://library.vcvrack.com/Fundamental/ADSR) and [VCA-2](https://library.vcvrack.com/Fundamental/VCA), [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster), [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey), [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) and [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto).

Run `python audio/tools/tape_saw.py` from the repository root to generate both copies under `build/saw`. Only the portable copy belongs here.
