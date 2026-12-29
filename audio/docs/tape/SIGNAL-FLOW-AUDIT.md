# Tape — feedback and head timing audit

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Saw test](../../examples/tape/README.md)

This audit covers integration revision `3a0d38ff72d4f1054b76ad856c1cb3cc06457c2f`. This is a diagnosis of the current build. The design options below are proposals.

## Follow-up — separate echo strip

The development build now uses independent stereo storage and magnetic state for the recorder and the continuously writing echo strip. The sections below document the earlier single-track baseline. See the [saw test](../../examples/tape/README.md) for the updated listening exercise.

Replaying the same 44.1 kHz Rack comparison with the updated patch (Spacing centered, source Live) reproduced the reference exactly before each change. These are four-second RMS differences in volts after the timed take ended.

| Change | Main | Echo | Recorded loop |
|---|---:|---:|---:|
| Feedback 0 to 80% | 0.02699 | 0.05399 | 0 |
| Spacing 50 to 90% | 0.07252 | 0.14504 | 0 |
| Drive 0 to 90% | 0.13149 | 0.26298 | 0 |

In the 48 kHz short-burst test with normal feedback at 80%, the first and sixth seconds measured 0.122864 and 0.000002 V RMS. The new [regression test](../../tests/tape_saw.cpp) covers all three sources, printing, preservation of a clean take and decay. Regenerate is a separate opt-in mode and may sustain or build up repeats.

## Why the two controls appear dead

The recorder and the echo share one writable stereo track. The three echo heads read that track. They do not have a separate delay line. Feedback is an input to the write path. Once a clocked take ends, the track becomes read-only. Echo continues to play a previously recorded signal, even if the live input goes silent. Turning Feedback down cannot remove repeats already printed on that track.

```mermaid
flowchart LR
  In[Live input] --> Dry[Dry gain]
  Dry --> Main
  In --> Sum[Write sum]
  Sum --> Gate{REC or DUB}
  Gate -->|writing| Rec[Record filter, Drive, magnetic or soft stage]
  Rec --> Tape[Stereo ring]
  Tape --> Prev[Previous lap]
  Prev --> LoopOut[LOOP L/R]
  Prev -->|DUB only, 0.97| Sum
  Tape --> Heads[Three read positions and replay filters]
  Heads --> Gain[Individual levels, sum and soft limit]
  Gain --> EchoOut[ECHO L/R]
  Gain -->|0.96 × Feedback| Sum
  Gain --> Wet[Wet sum]
  Prev -->|Loop level| Wet
  Wet --> Mix[Wet gain]
  Mix --> Main[Main L/R]
```

[Deck audio path](../../src/tape/engine.hpp#L314) · [Clock and transport](../../src/tape/plugin.cpp#L156) · [Head positions](../../src/tape/engine.hpp#L265)

The saw patch arms one bar of 4/4 at 120 BPM. The first two useful clock edges establish tempo and start the take. About two seconds later, REC turns off. The patch continues with a 50% live dry contribution, three delayed reads of the recorded bar and zero direct loop contribution. The sequencer keeps playing the same notes, obscuring the distinction between the live and recorded sources.

## Rack measurements

The test used the device-neutral Saw Test in Rack 2.6.6 at 44.1 kHz. The development profile and test profile used identical plugin binaries. The personal and portable patch versions have the same synth routing. An initial run with a concurrent audio device failed the null check and was discarded.

1. Step the engine one frame at a time for eight seconds. Enable RUN after 250 ms. Capture Tape input, RUN, RST and CLK, and reference the left main, echo and loop outputs. Align the cable values with the processing frame by taking their values before each step.
2. Instantiate fresh copies of the same Rack model with the saved parameter values. Replay the captured input streams. The unmodified replay matched every reference sample on all three observed outputs.
3. For each row, change only that parameter 250 ms after REC falls. Measure the RMS of the sample-by-sample difference against the reference over four seconds. Values are volts of difference, not output loudness. A zero here means no differing samples.

| Control | Test value | Main | Echo | Loop |
|---|---:|---:|---:|---:|
| Length | 1/16 | 0 | 0 | 0 |
| Speed | 0.5× | 0.07041 | 0.14082 | 0.13116 |
| Spacing | 740 ms | 0 | 0 | 0 |
| Wow | 80% | 0.06142 | 0.12284 | 0.11910 |
| Head 1 | 0% | 0.03851 | 0.07702 | 0 |
| Head 2 | 0% | 0.02690 | 0.05380 | 0 |
| Head 3 | 0% | 0.01853 | 0.03707 | 0 |
| Feedback | 80% | 0 | 0 | 0 |
| Drive | 90% | 0 | 0 | 0 |
| Wear | 90% | 0.00283 | 0.00565 | 0.00532 |
| Loop | 80% | 0.03716 | 0 | 0 |
| Mix | 100% | 0.07835 | 0 | 0 |

- Muting the live input during PLAY changed the main output by 0.05996 V RMS. Echo and Loop matched exactly. Pausing Tape passed the live input to the main output within 0.00000012 V.
- Setting Feedback to 80% **before** the take changed the echo by 0.32871 V RMS over the pre-roll and recording interval and 0.50457 V RMS during the next four seconds. This was an offline stress test.
- With only head 2 changed to Free in both runs, changing Spacing from 240 to 740 ms altered Echo by 0.07586 V RMS. The free position hit the shared gap limit.
- Clocked capture forces 1× speed, zero wow and the direction latched at the start. In the last part of the take, changing Speed or Wow produced no difference. In PLAY both controls worked. Length in clock mode sets the **next** take. Drive changes what gets written. Wear affects record filtering and replay losses with Heads active.
- Stopping clock pulses retains the last measured head timing while the cable stays connected. Removing the cable clears the clocked length and returns to the free seconds mapping. In this patch 4/7 becomes about 7.29 seconds. Avoid unplugging CLK to audition a free head. Use the individual Free selector.

## Timing limits

The free base interval is the smaller of the requested 20–820 ms and 30% of nominal loop length. Each free head multiplies this base by its own ratio. A synced head instead uses its note duration times nominal tape speed, limited to a lap. The timing selector marks overlong notes with an exclamation mark. The global free cap is silent. The upper graphic separates housings for legibility. The lower waveform is the timing reference.

Measured with the standalone engine at 48 kHz, 120 BPM, 1× and no wow. Synced heads are set to 1/16, 1/8 and 1/4.

| Take | Nominal lap | Maximum free base | Knob stops changing the base at | Actual synced times in ms |
|---|---:|---:|---:|---|
| 1/16 | 125 ms | 37.5 ms | 2.19% | 125 / 125 / 125 |
| 1/8 | 250 ms | 75 ms | 6.88% | 125 / 250 / 250 |
| 1/4 | 500 ms | 150 ms | 16.25% | 125 / 250 / 500 |
| 1/2 | 1 s | 300 ms | 35% | 125 / 250 / 500 |
| 1 bar | 2 s | 600 ms | 72.5% | 125 / 250 / 500 |

With a fresh 1/16 take, all three heads read the previous lap. It is empty throughout the first pass. The measured echo was zero while writing, then identical at 0%, 50% and 80% feedback in the test. Even turning Feedback up **before** recording cannot create a repeat here. A pre-existing take can behave differently.

## Feedback gain and replace behavior

The return uses the level-weighted sum of all three heads, after soft limiting. The saw patch uses 0.83 + 0.58 + 0.40 = 1.81. The nominal sum times the return coefficient at 80% is about 1.39 before the record and playback stages. This is a gain estimate for aligned signals, not a universal oscillation threshold. Phase, filtering, saturation, drive and overdub all matter. The output limiter bounds the echo sum but does not guarantee a decaying feedback loop.

Offline test with continuous writing, the same three delays and levels, default magnetic model, zero Drive and Wow, Wear 10%, and one 50 ms saw burst (0.16 normalized peak, 180 samples per cycle at 48 kHz). The table gives left echo RMS in volts for selected one-second windows.

| Feedback | Second 1 | Second 2 | Second 3 | Second 6 |
|---|---:|---:|---:|---:|
| 25% | 0.1094 | 0.0053 | 0.00010 | <0.00001 |
| 50% | 0.1347 | 0.0334 | 0.00639 | 0.00006 |
| 70% | 0.1814 | 0.1599 | 0.1835 | 0.7846 |
| 80% | 0.2242 | 0.4348 | 1.3283 | 3.4672 |

A second test put a burst near the end of a two-second take, rewound, then wrote silence for a full lap in Replace. The following loop measured 0.00006 V RMS with no feedback and 0.03651 V RMS with 50% feedback. Before the new write reaches the read positions, those positions can still feed old material back into the new take. This is consistent with a shared tape, but it makes Replace different from starting with a cleared delay line.

## Recommended next steps

1. **Make control state explicit.** Explain in the panel or tooltip when Feedback and Drive apply, distinguish the next take from the current loop, and show effective head times and limits. Indicate when every head is synchronized. Preserve the selected note values.
2. **Separate live echo from loop storage.** Keep the clocked one-pass recorder. Offer a live echo path with its own continuous delay memory, fed by live input, the recorded loop, or a mix. Route its return into that memory. Make printing the wet signal to the loop explicit. Preserve the existing single-track behavior for users who want destructive tape recording.
3. **Revisit the timing range.** Scale free travel to the available range or limit each head independently. For synchronized heads, keep exact notes by default. A separate optional shared timing multiplier could stretch the rhythm, with a clear 1× position. Avoid silently detuning the displayed notes.
4. **Control the return path.** Scale or limit feedback separately from the audible head sum. Keep intentional regeneration available explicitly. Verify decay with one and three heads, coincident delays, drive and overdub. Test that turning feedback down in the proposed live path stops regeneration without altering the stored take.

The existing `make -C audio test-tape` suite passed. It explicitly checks that a frozen take does not accumulate repeats. The main issue is the mismatch between one-pass recording and the expected always-live echo behavior.
