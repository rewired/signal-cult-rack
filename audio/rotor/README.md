# Still Current

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

An eight-bar loop in D minor at 94 BPM. Four instances of rotor supply all the audio. Use a Signal Cult build that includes rotor. In the portable patch select an output device on Audio 2. Start at low volume. Press RUN to start, tap RST to return to the opening chord, then switch RUN off to silence the patch.

| Bar | Harmony including the reply | Bass | Reply pitch class |
|---|---|---|---|
| 1 | Dm9 | D2 | E |
| 2 | B♭maj7 | B♭1 | F |
| 3 | Fmaj7/A | A1 | C |
| 4 | Cadd9/G | G1 | D |
| 5 | Gm9 | G1 | A |
| 6 | B♭maj9 | B♭1 | C |
| 7 | Em7♭5 | E2 | B♭ |
| 8 | A7♭9 | A1 | G |

Listen for the D dropping to C♯ above the held G and B♭ in the last two bars. The resolution comes on the next pass. The two three-voice pads sit four cents either side of concert pitch. Their optical widths move in opposite directions. To hear the optical pickup more clearly, raise BLEND on Velvet left and Velvet right together.

| Shortcut | Destination |
|---|---|
| Shift+1 | RUN and RST |
| Shift+2 | Close voicings |
| Shift+3 | Afterbeat |
| Shift+6 | Low pulse |
| Shift+7 | Velvet left |
| Shift+8 | Glass reply |
| Shift+9 | Left mix |

Run `python demo.py <plugin-root> <output-directory>` to generate portable and personal copies. Only distribute the portable copy.

## Required modules

- [Signal Cult](https://library.vcvrack.com/SignalCult) with rotor from the local development build
- [Audio 2](https://library.vcvrack.com/Core/AudioInterface2), [Clocked](https://library.vcvrack.com/ImpromptuModular/Clocked), [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster)
- [Pulses](https://library.vcvrack.com/Fundamental/Pulses), [Unity](https://library.vcvrack.com/Fundamental/Unity), [SEQ-3](https://library.vcvrack.com/Fundamental/SEQ3), [Merge](https://library.vcvrack.com/Fundamental/Merge), [ADSR](https://library.vcvrack.com/Fundamental/ADSR)
- [Sum](https://library.vcvrack.com/Fundamental/Sum), [VC Mixer](https://library.vcvrack.com/Fundamental/VCMixer), [VCA](https://library.vcvrack.com/Fundamental/VCA)
- [Glue](https://library.vcvrack.com/Stoermelder-P1/Glue), [Goto](https://library.vcvrack.com/Stoermelder-P1/Goto), [Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey)

## Slip Current

Append `--slip` to the generator command for a second interpretation of the same eight bars. RUN and RST work as above. Listen through a full loop. The bass motor advances the optical pickup and sets the timing of the bright accents, so their position depends on the path through the harmony.

| Shortcut | What to listen for |
|---|---|
| Shift+1 | RUN starts all four banks. RST re-aligns shafts and clock. |
| Shift+2 | Close voicings keep a common chord reference across the stereo field. |
| Shift+3 | The three rows set brake pressure, inertia and reverse direction. |
| Shift+6 | Brake drum uses a two-period dynamo with four optical bars. The last eighth applies a hard brake. Adding inertia on earlier steps briefly pulls the pitch down. |
| Shift+7 | Freewheel disconnects for the last 32% of each bar. Its left-hand chord drifts below the right-hand reference. The bass shaft phase moves its receiver. |
| Shift+8 | Backspin uses brush impulses on eighths 2, 5 and 7. The last two push in reverse. ENERGY opens its level in both mixers. Its signed RPM changes the right chord pulse width. |
| Shift+9 | Compare the left and right balances. The right motor blends in a fifth (12 bars against 8 magnetic periods) according to the energy of the coasting chord. |

To hear the mechanical timing, watch the **128 rev** envelope. The bass INDEX fires it every 128 shaft turns and briefly favors the optical octave on Backspin. Reduce BRAKE Influence on Brake drum to zero, restart and compare where those accents fall.

## Counterturn

Run `python counterturn.py <plugin-root> <output-directory>` to generate both patches. Counterturn uses the same chord sequence as Still Current. It replaces Clocked with two rotor drives. Add [VCV Gates](https://library.vcvrack.com/Fundamental/Gates) and [VCV MIX](https://library.vcvrack.com/Fundamental/Mixer) to the dependencies above. Impromptu is not required.

Press RUN once. Both drives start under their own power. Each INDEX output emits a short pulse every 128 shaft revolutions. There is no fixed BPM. Listen for the varying distance between chord changes and the occasional double attack when the motors cross their index marks close together.

- A advances the sequence that sets B's speed, the clutch on the bass and the direction of Backspin.
- B advances the chord and bass sequences. The third row of the bass sequence sets A's speed.
- The bass contributes a third INDEX pulse to the accent train. Gates stretches the incoming pulses to 95 ms for Backspin. Its LOAD starts at 27.5%. Try reducing it to hear the short scratch stretch into a longer glide.
- RUN and RST initialize the patch. RST also returns the shafts and sequences to their starting positions. If you hold BRAKE on either drive its partner keeps turning. Release BRAKE to rejoin.

### Motor mix

The BODY knobs on all six rotors are at zero. Leave them there to avoid doubling the motor sound. The dedicated BODY outputs remain active, including the two drives. Both three-voice banks are summed separately before all six signals enter a mono mixer. Its result is added equally to both stereo channels before the RUN mute.

Use the two PatchMaster knobs below RST. BODY starts at 10% and DRY at 83%. BODY sets the common housing level and DRY sets the stereo pickup level. Turn DRY down to hear the motors alone or BODY down to hear the pickups alone. Begin with a low monitoring level before raising both.

| Shortcut | Destination |
|---|---|
| Shift+1 | RUN, RST, BODY and DRY |
| Shift+2 | A, impulse drive |
| Shift+3 | B, harmony drive |
| Shift+4 | B speed, clutch and direction sequence |
| Shift+5 | Housing sum |
| Shift+6 | Bass |
| Shift+7 | Coasting chord |
| Shift+8 | Backspin |
| Shift+9 | Left pickup mix |

## Handwheel

Run `python counterturn.py <plugin-root> <output-directory> --master` for the single-drive version. Use the same dependencies as Counterturn and a rotor build with Gearbox. A build without Gearbox will run this patch eight times too slowly.

Start with RUN. The master runs in FREE mode. Its INDEX is the only periodic timing source. Each pulse advances the rhythm by one eighth note. The first step of that sequence clocks the two harmony lanes once every eight pulses. Stopping the transport mutes the clock while the motor coasts. RST restarts the motion and returns the sequences to step one.

The DRIVE controls beside RUN set TEMPO (48–180 BPM unloaded), INERTIA, BRAKE and LOAD. The starting speed is 3,008 RPM, giving 94 BPM with one output cycle per 16 turns. Turn LOAD up to slow the shaft, then release it. Raise INERTIA to stretch the recovery. BRAKE can stop the clock completely. The master PHASE sawtooth sweeps the receiver angle on the left pad. The Backspin brush motor still uses 27.5% load. BODY and DRY control the five housings and four pickup banks independently.

Right-click the master or open POLES. Under Gearbox, change Motor turns to 8 to double the pulse rate without changing the shaft speed. Restore 16 before trying other ratios. Output cycles is the numerator. For three events every two revolutions choose 3 cycles and 2 turns. Downstream sequencers can miss events at extreme speeds.

| Shortcut | Destination |
|---|---|
| Shift+1 | RUN, RST, BODY, DRY and DRIVE |
| Shift+2 | Master shaft |
| Shift+3 | Close voicings |
| Shift+4 | Rhythm, clutch and direction |
| Shift+5 | Housing sum |
| Shift+6 | Bass |
| Shift+7 | Freewheel and its angle modulation |
| Shift+8 | Backspin |
| Shift+9 | Left pickup mix |

## Night Drive VIS

The centered rotor title uses the Signal Cult dark-panel SVG and the lowercase Oxanium SemiBold outlines. The shader embeds both, so Rack needs no separate title asset. To regenerate the outlines after an artwork update, install FontTools and run `python rotor_brand.py <plugin-root>` before rebuilding the patches.

Run `python counterturn.py <plugin-root> <output-directory> --visual` with the combined development build containing rotor and gearbox. Use the same dependencies as Handwheel. [Shader Rite](https://docs.signal-cult.works/video/#ShaderRite), [Shader Rite CV](https://docs.signal-cult.works/video/#ShaderRiteCV), [Format Master](https://docs.signal-cult.works/video/#FormatMaster) and [Monitor](https://docs.signal-cult.works/video/#Monitor) are included in Signal Cult. The shader is embedded. The separate [GLSL source](night-drive.glsl) is for editing.

Press Shift+1 and start RUN. The central red disc follows the master. From the upper left in reading order the smaller discs follow Brake drum, Freewheel, Fixed fifth and Backspin. Each bright pointer follows geared PHASE, the outer arc measures absolute RPM and the trail changes direction with rotation. ENERGY lights the spokes. All five discs follow the voice selected on each rotor. BARS and WIDTH set the optical pattern, the small inner marks show POLES and the triangle shows receiver ANGLE and GAP. The graphic follows the motor signals even when the audio is muted. For a larger view, use the monitor window.

The master sends two INDEX pulses per beat. With 16 TURNS and 1 CYCLE, 188 pulses per minute gives 94 BPM. Try shifting to 12 turns while the motor runs, then back to 16. For a subtle automatic shift, patch the bass PHASE to TURNS and raise its ring to +2%. The other input controls CYCLES. Unplug the CV or center the ring to restore manual control.

Backspin receives one short kick on the eighth bar. SCRATCH sets its contribution to both pickup mixes. At zero its housing can still be heard through BODY, and its rotation still modulates Fixed fifth. RST returns the phrase to the first step.

| Shortcut | Destination |
|---|---|
| Shift+1 | Monitor, RUN, RST, BODY, DRY and SCRATCH |
| Shift+2 | Master shaft and gearbox |
| Shift+3 | Close voicings |
| Shift+4 | Rhythm, clutch and direction |
| Shift+5 | Shader and CV |
| Shift+6 | Bass |
| Shift+7 | Freewheel |
| Shift+8 | Backspin |
| Shift+9 | Left pickup mix |
| Shift+0 | Housing sum |

Each motor has its own gearbox. Leave the four audio gearboxes at 1:128 to keep the original geared motion. Connect each VIS output directly to the first CV input of one bank. Use a build with polyphonic Shader Rite banks. An individual row cable overrides that one channel. Set every base to 0% and Influence to +100%. Use Shader Rite for the master and four adjacent Shader Rite CV expanders for bass, Freewheel, Fixed fifth and Backspin in that order. Each bank carries eight unipolar signals at 0–10 V. Choose the same VOICE on rotor that you want to see in the monitor.

| Channel | Value | Scale |
|---|---|---|
| 1 | Geared phase | One turn |
| 2 | Shaft speed | −7500 to +7500 RPM |
| 3 | Energy | Same as ENERGY |
| 4 | Bars | 10 V for 64 |
| 5 | Width | 10 V for 100% |
| 6 | IR angle | −180° to +180° |
| 7 | Gap | 0.5 to 5 mm |
| 8 | Poles | 10 V for 64 |

Try changing the master from 2 to 6 bars. The red disc should show six sectors. Narrow WIDTH, then move ANGLE to turn the sensor without shifting the pattern. VIS follows CV changes as well.

## Countershaft

Generate the performance version with `python counterturn.py <plugin-root> <output-directory> --show`. It uses the five direct VIS connections from Night Drive VIS. Start RUN at low volume. RST brings the master and the sequencers back to their opening position. DRUMS controls the percussion bus independently of DRY, BODY and SCRATCH.

The eight bars start at 108 BPM. Each master INDEX pulse plays an eighth. Bars 4, 7 and 8 request reverse on the master, bass and two chord motors. [Bogaudio CMP](https://library.vcvrack.com/Bogaudio/Bogaudio-Cmp) compares measured RPM to zero. [8vert](https://library.vcvrack.com/Fundamental/8vert) sends 2 V in reverse and zero otherwise to the direction input of the [Count Modula gate sequencer](https://library.vcvrack.com/CountModula/GateSequencer16b). Its 16 steps run backwards while RPM is negative. The chords still advance and the percussion envelopes play normally.

The kick uses [VCO](https://library.vcvrack.com/Fundamental/VCO) with pitch decay. [Noise](https://library.vcvrack.com/Fundamental/Noise) and [VCF](https://library.vcvrack.com/Fundamental/VCF) supply the snare and hat. The master commutator adds a fourth hit. Two [Delays](https://library.vcvrack.com/Fundamental/Delay) spread the kit across the stereo field. The monitor shows signed shaft RPM and optical bars for each motor. BPM is calculated from master speed for the supplied 1:16 gearing with two pulses per beat. If you change the ratio, adjust the divisor in the shader.

| Shortcut | Destination |
|---|---|
| Shift+1 | Monitor and transport |
| Shift+2 | Reversible drum pattern |
| Shift+3 | Drum envelopes |
| Shift+4 | Drum mixer and delays |
| Shift+5 | Shader and CV banks |
| Shift+6 | Master shaft and gearbox |
| Shift+7 | Chords |
| Shift+8 | Bass rotor |
| Shift+9 | Pickup mix |
| Shift+0 | Housing sum |

## Iron Return

Run `python -B iron_return.py <plugin-root> <output-directory>` with Python and NumPy to generate a personal and a device-neutral patch. The optional third argument sets the directory for the installed personal WAV. Copy the generated stereo file there before opening that copy. The drum loop is original and generated locally by `iron_loop.py`.

This version uses [Drift](https://docs.signal-cult.works/audio/drift/) and [NYSTHI Simpliciter](https://library.vcvrack.com/NYSTHI/Simpliciter) with the five rotor and gearbox pairs. Keep **Iron Return.wav** with the patch. Simpliciter saves an absolute sample path. If you move the files to another computer, regenerate them there or reload the WAV in Simpliciter and save the local patch. Keep its negative CV option enabled.

Press RUN once. The [Gates](https://library.vcvrack.com/Fundamental/Gates) one-shots leave 0.85 seconds of silence, start the master by itself and apply BRAKE at 3.9 seconds. At 5.25 seconds the master starts from home and the signed sampler drive opens. The [Process](https://library.vcvrack.com/Fundamental/Process) slew lets the timers arm before RUN reaches the two [comparators](https://library.vcvrack.com/Fundamental/Compare). [Logic](https://library.vcvrack.com/Fundamental/Logic) limits the brake to the last part of the intro. RST restarts the introduction. Guard blocks the previous direction or solo command for 6.5 seconds, and Tails mutes the echoes until the song starts. Only INDEX clocks Drift.

Drift receives two pulses per quarter note. Its 64 steps contain eight bars at 108 BPM. Track 1 plays the hook, track 2 drives the bass, tracks 3–5 form the chords and track 6 commands reversals. In bars 5 and 6, track 6 sends −1 V for the solo. This holds REV low and fades the drum and housing buses while the hook, bass and reply rest. The kit keeps moving under the fade. Track 6 returns to +2 V for reverse in bar 7. The bass envelope moves the IR receiver on the hook voice continuously.

**Reply** is the lower-right disc. Track 8 tunes the shaft one eighth before each answer. Track 7 triggers [Reply pulse](https://library.vcvrack.com/Fundamental/ADSR), opening both pickup mixers and widening the optical bars. Turn REPLY down to isolate the hook. The shaft continues to turn and BODY still carries the housing.

**Afterglow** is the lower-left disc. The same three Drift pitches feed rotor voices 1–3 on the left and 4–6 on the right. Master gearbox SIN drives the left vibrato and COS drives the right, a quarter turn apart. [Sway](https://library.vcvrack.com/Fundamental/VCA) scales both with master ENERGY. [L/R CV](https://library.vcvrack.com/Fundamental/Merge) routes them to FINE. [Voices](https://library.vcvrack.com/Fundamental/Split) separates the pickups for the L and R chord mixers. [Body meter](https://library.vcvrack.com/Fundamental/8vert) halves the combined housing level on the common BODY bus.

Turn **VIBRATO** under DRIVE on PatchMaster to scale both Sway channels together. Zero centers the needles. The saved 75% gives about ±17 cents at 3456 RPM, while 100% gives about ±23 cents with FINE Influence at +24%. At 1:16 the rate is 3.6 Hz. Try pulling the knob down in bar 4 and opening it through the chord solo. The patch repeats the solo automatically. The live knob moves in the video are a performance. Apply BRAKE to slow the motion and return both sides to pitch. Reverse the master to swap which side leads.

**BODY** below the logo shows the global PatchMaster setting in percent, even when the solo fade closes. The master P7 input reads the first Body meter row. The displayed master gap is fixed at 2 mm. The second row halves the two banks of housing voices before summing them.

The sampler reads one stereo loop in either direction. A motor turn advances the playhead by 1/256 of the loop. The speed control uses a zero base, +1 octave and a CV gain of 5/9.216. The RPM output delivers ±4.608 V at ±3456 RPM. ENERGY fades the playback near rest. Raise BRAKE gradually to slow the whole kit, including its transients and room tails. Use DRUMS to set the level. The turquoise strip tracks the sampler ramp at Shader Rite P8, overriding the master pole lane. The graphic assumes two master poles and 1:16 gearing. The lower-left disc uses P7 and P8 of Chord + L/R sway for the two Sway outputs. Both inputs use 50% base and +100% Influence. The blue L and pink R hands show the bipolar CV sent to FINE after ENERGY scaling. The hands follow the Sway levels, while the FINE ring adjusts pitch depth downstream. This disc draws the patch settings of 1.2 mm gap and eight poles as constants. The other three outer discs retain all eight live values.

| Shortcut | Destination |
|---|---|
| Shift+1 | Monitor, RUN, RST and performance controls |
| Shift+2 | Drift melody and direction |
| Shift+3 | Stereo drum playhead |
| Shift+4 | Drum gain |
| Shift+5 | Shader and playhead input |
| Shift+6 | Master drive |
| Shift+7 | Hook rotor |
| Shift+8 | Bass rotor |
| Shift+9 | Pickup mix |
| Shift+0 | Housing sum |
