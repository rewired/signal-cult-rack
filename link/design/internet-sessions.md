# Signal Cult Link — Internet sessions without a VPN

**Future concept · 2026-12-20 · No release scheduled**

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/) · [Current Link behavior](../README.md)

## A distributed modular synthesizer

An artist in Hamburg sends a polyphonic chord sequence. A musician in Berlin
patches the incoming pitch and gates into a local synth. A third artist in
London sends drum triggers and modulation back to both. The same signals
drive a generative video patch. Each computer renders its own sound and image.
Hearing the other artists' audio would require a separate monitoring solution.

The goal is to join from Rack without installing a VPN, opening router ports
manually or creating a service account. Keep LOC and LAN fully functional
offline. Preserve existing SEND and RECEIVE routing, saved patches, voice order
and all four signal types (CV, V/OCT, GATE and TRIG).

## From the SESSION panel

1. Select NET alongside LOC and LAN. Create a private session and copy a
   short-lived invitation. A guest chooses Join and pastes it into Rack.
2. Show each participant's connection type (direct or relay), round-trip time,
   jitter and packet loss. Keep the existing artist and bank selection in RECEIVE.
3. Choose a timing mode. Allow the host to lock admission, remove a participant
   and invalidate invitations. Anyone can leave.

## Connection design

Use an HTTPS service to exchange temporary session and WebRTC connection
information. **Netlify Functions are a candidate for this step.** Keep the
service API portable and expire its temporary records. No musical stream
should pass through the functions.

Use WebRTC DataChannels between native Rack clients. Try direct connections
with ICE and STUN. Provide a separate TURN relay when direct connectivity
fails, and offer relay-only mode for participants who want to hide their IP
address from peers. Start with two peers, then measure upload and CPU cost
for a small group before setting a participant limit.

Keep the current LAN discovery and TCP transport separate. Preserve SCL2
mutual authentication and end-to-end protection. Keep session keys on the
endpoints and out of server logs, URLs and patches. Review invitation
authentication, TURN credentials and key rotation on participant removal
before opening a public service. Avoid storing signal history.

Consider a separate, self-hostable `rewired/signal-cult-link-server` repository
for signaling and an optional web lobby. Compare Netlify plus TURN with a
small VPS. If using Netlify, limit its GitHub installation to the service
repository. No hosting provider or new repository has been selected.

## Timing is the musical decision

| Mode | Playback rule | First use case |
| --- | --- | --- |
| LIVE | Apply the newest value as soon as possible. Discard stale CV updates. | Filter sweeps and visual modulation |
| SYNC | Timestamp events against a shared clock and buffer playback at every endpoint, including the sender. | Matched drum hits |
| QUANTIZED | Schedule changes for a future shared sixteenth, eighth, quarter or bar boundary. | Drift pattern changes and visual scenes |

For example, if a trigger arrives after 24 ms and 41 ms at two receivers,
all three artists could target playback at 80 ms. The sender needs a delayed
local monitoring path too. A direct patch cable would still play early.
These numbers illustrate the trade-off, not measured performance.

Keep Ableton Link optional on each LAN. Design a separate internet timebase
for clock drift, tempo, beat phase, RUN and reset. Decide how late events,
tempo changes and reconnects affect each mode.

## First experiment

- Connect two Rack instances on different home networks. Test both direct
  and forced TURN paths with the existing LAN16 signal patterns.
- Compare the current roughly 8 ms CV sampling interval with measured
  end-to-end delay, jitter and bandwidth at 16 voices per cable. Test whether
  continuous values and discrete edges need separate delivery policies.
- Introduce loss and reordering. Check for stuck gates, duplicate triggers,
  stale pitch and replayed events after reconnect. Verify safe disconnects.
- Record local and remote trigger outputs against a common reference. Compare
  LIVE, buffered SYNC and a next-bar change at 120 BPM. Use the measurements
  to choose a buffer range and late-event policy.
- Shut down the signaling service and verify that LOC and LAN still work.

References include the [current network implementation](../src/network.cpp),
[WebRTC peer connections](https://webrtc.org/getting-started/peer-connections),
[Netlify Functions limits](https://docs.netlify.com/build/functions/configuration/)
and [Ableton Link's local network model](https://help.ableton.com/hc/en-us/articles/209776125-Link-features-and-functions-FAQ).
