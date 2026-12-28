# Tape modelling and reuse

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

## What the current engine does

The engine stores one stereo loop and reads three equally spaced positions behind the write head. All heads share direction and speed. A low-pass filter and a memoryless tanh curve color the recording. Two deterministic oscillations vary speed. The filter has memory, but the saturation curve has no magnetic state. None of the third-party DSP below has been incorporated.

## References and scope

| Reference | Useful finding | Reuse decision |
| --- | --- | --- |
| Jatin Chowdhury, [Real-Time Physical Modelling for Analog Tape Machines](https://dafx.de/paper-archive/2019/DAFx2019_paper_3.pdf), DAFx 2019 | Jiles-Atherton magnetization and wavelength-dependent losses from gap, head spacing and tape thickness. The Sony TC-260 measurements provide a reference for validation. | The article states [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). Credit author and source, link the license and identify adaptations. This does not license the plugin code. |
| Otto Mikkonen et al., [Neural Modeling of Magnetic Tape Recorders](https://www.dafx.de/paper-archive/2023/DAFx23_paper_51.pdf), DAFx 2023 | Evaluate nonlinear recording, transport fluctuations and additive noise independently. This separation is useful even for a deterministic DSP implementation. | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) for the paper. The [research code](https://github.com/01tot10/neural-tape-modeling/blob/master/LICENSE) is MIT. External recordings, weights and dependencies need their own checks. |
| [Digital Modelling of the Roland RE-201](https://static.sched.com/hosted_files/adc23/6d/Digital%20Modelling%20of%20the%20Roland%20RE-201.pdf#page=22), ADC 2023 | Fractional delay interpolation and the time it takes for the motor to reach a new speed. | Technical reference only. No slides or assets to redistribute. |
| Chris Johnson, [Airwindows ToTape6](https://github.com/airwindows/airwindows/blob/master/plugins/WinVST/ToTape6/ToTape6Proc.cpp) | A lightweight reference for irregular flutter and low-frequency head resonance. | [MIT](https://github.com/airwindows/airwindows/blob/master/LICENSE). Retain the file attribution and full copyright and license notices if adapting code. Exclude host SDK code. |
| [CHOW Tape Model](https://github.com/jatinchowdhury18/AnalogTapeModel) | Compare a detailed physical implementation with the paper. | The desktop project declares [GPLv3](https://github.com/jatinchowdhury18/AnalogTapeModel/blob/master/LICENSE). Review individual files and dependencies before any reuse. |
| [Kaseta](https://github.com/zlosynth/kaseta#license) | A four-head Eurorack delay provides a useful comparison for routing saturation and feedback. | Software GPLv3. Hardware and documentation have separate licenses. |

## Recommended experiment

1. Keep the existing transport, loop and CV. Apply a speed-dependent replay filter to the loop and all three taps before their output split. Feed the colored echo back into the recording stage exactly once. A stationary tone should lose treble at lower tape speeds and become progressively darker on repeated passes.
2. Replace the periodic-only flutter with bounded, seeded fluctuations shared by both channels and all heads. Check with a 3.15 kHz test tone. Measure pitch variation and stereo phase at 0.5x, 1x and 2x.
3. Isolate magnetization behind a switchable record stage. Compare the current curve against a stateful approximation with matched loudness. Measure harmonic distortion, aliasing, DC offset, silence after erase and CPU cost at 44.1, 48, 96 and 192 kHz. Keep high-feedback and overdub tests separate.
4. Defer learned models and recorded noise. Add neither training data nor external runtime dependencies to the Rack build for this experiment.

## License boundary

Prefer an independent implementation from the published methods. [Section 69a(2) UrhG](https://www.gesetze-im-internet.de/urhg/__69a.html) distinguishes underlying ideas from protected program expression. It does not clear patents, recordings, diagrams or third-party assets.

The combined plugin declares GPL-3.0-or-later. Software restricted to GPLv3 can be combined under version 3 subject to the applicable obligations, including notices, license, change marking and corresponding source on binary distribution. Do not promise a later-version option for code without that grant. See [GPLv3 sections 4-6 and 14](https://gcc.gnu.org/onlinedocs/libstdc%2B%2B/manual/appendix_gpl.html). Before copying any source, pin the revision and verify the actual files and dependencies. Keep a portable engine independent of GPL-only implementations if future distribution terms are undecided. This is a technical review, not a patent or legal clearance.
