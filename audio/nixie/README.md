# Cold Cathode 147

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Open the patch with the development build containing Cold Cathode and Cathode Overdrive. Select an Audio 2 output in the portable copy. Start at low volume. Press RUN once to start all three patterns and open the stereo mute. Press RUN again to stop. Tap RST to return all lanes to step 1.

| Gate | Steps at 96 BPM | Pattern (1 = on) |
| --- | --- | --- |
| 1 | Quarter notes | 10110100 |
| 4 | Eighth notes | 11001010 |
| 7 | Sixteenth notes | 10100111 |

The sine stays at a fixed pitch. All three gates fire on the first step. Watch the requested digits on the expander and compare their glow in the tube. The discharge model shares current, so one digit can dominate. Turn CHAR from 100% down to zero and back to hear how the electrode geometry changes the result. Right-click Cold Cathode to adjust anode mesh opacity and ambient light. Both affect only the rendering.

Use Shift+1 for RUN and RST, Shift+2 for the three sequences and Shift+6 for the tube.

## Slow Glow

Three bipolar sine LFOs restart together on RUN and RST. Two extra VCA-2 modules block modulation when stopped. CHAR stays at 100% and DRIVE is set to 26%.

| Target | Period | Influence | Approximate range |
| --- | ---: | ---: | ---: |
| CURRENT | 7 s | +78% | 0.56–3.29 mA nominal |
| BALLAST | 13 s | +56% | 14.8–59.6 kΩ |
| MEMORY | 23 s | +88% | 0.076–32.8 ms |

Use Shift+3 to see the three LFOs. Watch for short glowing wire sections around five seconds in, as CURRENT falls and BALLAST is still high. Compare those with the longer arcs around nine seconds in. The gate sequence repeats every five seconds while the modulation continues. To isolate one movement, set the other two Influence rings to zero.

Run `python demo.py PATH_TO_PLUGIN_CHECKOUT` to generate both device variants under `build/nixie147`. Append `--glow` to build Slow Glow under `build/nixie147-glow`. Distribute only the portable copy.

## Slow Glow Stereo

Run `python demo.py PATH_TO_PLUGIN_CHECKOUT --stereo` to build both copies under `build/nixie147-stereo`. The top tube feeds the left output and the bottom tube feeds the right. Both share the sine, three sequencers and three modulation sources. The only intentional sound difference is the saved ignition seed. No stereo widening or delay is applied.

Use Shift+1 for transport, Shift+2 for the gates, Shift+3 for the LFOs, Shift+6 for the left tube and Shift+7 for the right. Start with RUN and listen on headphones for small differences at ignition. Controls on the two tubes are independent after loading. RST restarts the sequences and LFOs. Reload the patch to restart both seed streams.

## Tube controls

The light can split into separate regions on each wire. Sixteen sections per digit track local charge and glow. The response is a sound design model based on the drawing. It has not been calibrated against a physical tube. The patch stores a tube seed so ignition jitter repeats from a fresh start with the same input and sample rate.

POINT sets the separate decimal-point current from 0 to 0.7 mA. With a point gate patched, low turns the point off. High uses the requested current, with a 0.5 mA fallback when the knob is at zero and the point CV is unpatched. The point contributes to the current and light outputs. Removing the last digit cable returns control to DIGIT.

Right-click Cold Cathode to change either setting below.

- **Strike / quench pulse** defaults to 1 ms. Use 0.1 ms or one sample for closely spaced events. Pulses can merge if another event arrives before the previous pulse ends.
- **Oversampling** defaults to adaptive. The internal rate is 8x below 88.2 kHz, 4x from 88.2 kHz and 2x from 176.4 kHz. Fixed 8x keeps the original oversampling ratio at high sample rates at a higher CPU cost.

## Rack dependencies

- [CableColourKey](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey)
- [Pulses](https://library.vcvrack.com/Fundamental/Pulses)
- [Clocked](https://library.vcvrack.com/ImpromptuModular/Clocked)
- [PatchMaster](https://library.vcvrack.com/MindMeldModular/PatchMaster)
- [Unity](https://library.vcvrack.com/Fundamental/Unity)
- [VCA](https://library.vcvrack.com/Fundamental/VCA)
- [LFO](https://library.vcvrack.com/Fundamental/LFO)
- [VCO](https://library.vcvrack.com/Fundamental/VCO)
- [AudioInterface2](https://library.vcvrack.com/Core/AudioInterface2)
- [SEQ3](https://library.vcvrack.com/Fundamental/SEQ3)
- [Glue](https://library.vcvrack.com/Stoermelder-P1/Glue)
- [Goto](https://library.vcvrack.com/Stoermelder-P1/Goto)
