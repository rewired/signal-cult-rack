# Pitch Halo verification

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

## Rack identity

Pitch Halo keeps the Rack model ID `Ascend` and the existing manual fragment.
Lightfall and earlier personal patches load with the same ports and parameters.
The Windows rename check reproduced all eight orientation-corrected reference
frames byte for byte. Both Lightfall variants restored 23 modules, cable
routing, labels, six navigation targets, transport and stereo output.

## Reproduction

Build the combined plugin and the root Makefile target `video/build/vector-probe.dll`.
Run `video/tests/vector_rack.ps1 -Ascend` on Windows with Rack 2.6.6.
The test uses a disposable profile. The eight 640 × 360 RGBA buffers in
the session directory follow the style selector order. The first row is
the bottom of the image. Flip vertically for display. Composite over #090912 for the manual gallery.

## Timing and limits

The audio thread writes per-voice points to fixed 1,024-slot rings. It
records gate edges at sample resolution and sustained points at about
60 Hz. No locks, allocation or graphics calls are required in process().
Readers walk backwards from the published head and stop at reset or
nine seconds. If the history is exhausted before that boundary, the
renderer reports an overflow. Very dense retriggers can reach this limit.
A sustained gate keeps contributing points. A reset clears the history
and a gate still high on the next sample starts a new note.

Playback uses the sample clock. A repaint at the same project time shares
the prepared geometry. Resizing reprojects the history. Dropped video
frames do not discard gate edges. An engine discontinuity, including
resumption after bypass, or a sample-rate change starts a fresh history.
A detached renderer needs the input lanes from the start of playback.
History before the first recorded sample is unavailable.

## Local review

Rack Free 2.6.6 on Windows x64, GeForce RTX 2070, 48 kHz, 16 channels.
The combined development build loaded in an isolated profile. Its panel
measured 405 × 380 Rack units with 15 inputs and four outputs.

- All eight styles produced distinct images. The live evaluator and
  detached replay evaluator produced identical 8-bit readbacks for
  IMAGE, MASK and ALPHA with opposite output request orders. Each
  received the same generated input sequence on a separate module.
- ALPHA matched IMAGE opacity. VEC through Vector Render matched MASK.
  Disconnect, reconnect, repeated access, reset, a one-sample gate,
  mono gate broadcast, polyphonic hue, Latch, Live and Trace passed.
- Compared Light and Dark at 100%. All 25 markers selected their matching
  entry in both themes at 390 and 1440 pixels in the offline manual.
- No new third-party dependencies. The existing vector renderer handles
  antialiasing and coverage.
- Not exercised here: a saved take file through the encoder, bypass or
  deletion during rendering, physical knob gestures, sustained overload,
  Linux, macOS or other GPUs. No performance guarantee is inferred.
