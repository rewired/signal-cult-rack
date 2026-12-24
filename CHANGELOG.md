# Signal Cult for VCV Rack · Changelog

[Manuals and downloads](https://docs.signal-cult.works/) · [Published releases](https://github.com/rewired/signal-cult-rack/releases) · [Development guide](docs/2.2.0.md)

## 2.2.0 (unreleased)

Changes since [2.1.4](https://github.com/rewired/signal-cult-rack/releases/tag/v2.1.4) for the combined `SignalCult` plugin. Three new Video modules bring the total to 77. Patchport has a separate release cycle.

### Video

- **Scenes** stores eight snapshots of video controls. Recall a cut or fade immediately, on the beat or at the next bar. Hover over a pad to preview changes. Connect Drift to drive changes in either direction.
- **Scenes + 8** and **Scenes + 16** expand the bank to 40 pads. The [three guided patches](docs/scenes/TUTORIAL.md) demonstrate both directions of control and a Blend+ crossfade.
- **SVG** can morph between keyframes under CV control. The patch can store the SVG frames for recall.
- Fixed stale video frames, stacked cable removal, transport triggers, take automation and rendering history after jumps. Improved Mesh, Mesh CV, Shader Cult and Text Cue handling. See the [Video changelog](video/CHANGELOG.md) for details.

### Audio

- **Drift** cancels a pending scene change when CV returns to the current scene. This preserves playback and unsaved edits. Fixed capture, reset and timing after clock gaps.
- **Score** preserves gesture articulation and recovers older OMN imports. Fixed editing, polyphonic playback, transport and socket handling.
- **Filter Cult** keeps channel state independent when voices share filter coefficients. Fixed gate handling and analyzer updates. See the [Audio changelog](audio/CHANGELOG.md).

### Link and Internet sessions

- The optional [Link desktop bridge](link/internet/README.md) connects two Rack sessions over WebRTC with a signaling service and optional TURN relay. Direct TCP is also available. Run the bridge separately on both computers. Private LAN sessions still work with Rack alone.
- The bridge carries control signals. Audio, video and Ableton Link clock sync stay local. The [signaling service](link/internet/ops/OPERATIONS.md) supports key revocation, per-IP limits and monitoring.
- Fixed LAN16 event delivery and session cleanup. Bypassing SEND now releases gates and clears its signals. Bypassing RECEIVE discards queued hits. Unused sources free up slots.
- Fixed saving and reloading settings in Windows profiles with non-ASCII names. macOS uses the current Keychain API with the existing service and account identifiers.

### Panels, manuals and builds

- Aligned panel titles, selectors and action buttons. CV bank changes support undo. Video ports use signal colors and steady plug LEDs.
- Updated visual manuals, help navigation, interactive examples and Score lessons. The 3D tour has updated panels, surface textures and display covers.
- Added stricter compiler checks, package license checks, module regression tests and a Windows LAN16 transport watchdog. The optional desktop bridge has its own builds for Windows x64, Linux x64 and both Mac architectures.

### Before opening existing patches

- **Link now clips CV and V/OCT to ±10 V per voice.** Check patches that send wider ranges, including connections to older versions. Scale signals before SEND if needed.
- Earlier builds lack the three Scenes modules. Keep a copy of the original patch before saving with these modules. Use matching builds and [LAN16 examples](link/README.md) on both computers.
- The plugin ID remains `SignalCult`. For projects from earlier standalone betas, follow the [beta compatibility notes](README.md#opening-patches-from-earlier-betas).
