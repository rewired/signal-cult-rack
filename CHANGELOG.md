# Changelog

## v0.6.0

First public release of Signal Cult Video for VCV Rack. **Windows x64 only**, tested with Rack 2.6.6. The plugin manifest uses version 2.0.6.0.

### Video synthesis and performance

- Build a signal chain with 39 modules, from procedural noise and signed distance fields to layered compositing and feedback.
- Patch external effects into the feedback loop, shape its mask and choose a blend mode.
- Drive color stops with separate Color Sources and control parameter range, polarity, depth and offset with CV.
- Display audio with Vector Scope or convert between video and Rack signals.

### Recording

- Capture stereo audio alongside video. Use ProRes 4444 or FFV1 for transparency.
- Preserve audio timing after a buffer overflow by inserting silence at the gap and showing a warning.
- Stop stalled encoder writes after a timeout. Recording requires FFmpeg on the Windows PATH.

### Documentation

- Explore 46 example patches and 13 tutorials in the offline visual manual.
- Play Blacker Vespers and Druckkammer with stereo Recorder connections and follow scene markers on YouTube. **Druckkammer contains flashing images.** The music patches require additional plugins.

### Known limitations

- Rendering speed depends on the patch, resolution and hardware. Recorder reports repeated frames when it cannot sustain the selected frame rate.
- No macOS or Linux build is included.
