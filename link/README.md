# Signal Cult Link for VCV Rack

[Link changes and compatibility notes](../CHANGELOG.md#link-and-internet-sessions)

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [First connection with panel pictures](https://docs.signal-cult.works/link/#start) · [Erste Verbindung mit Bildern](https://docs.signal-cult.works/link/#start-de)

For Internet sessions, run the optional [Link desktop bridge](internet/README.md) alongside Rack on each computer. WebRTC uses a signaling service and supports an optional TURN relay. Direct TCP is available separately. The Rack plugin works on a private LAN without the bridge. See [Internet setup](https://docs.signal-cult.works/link/#internet) and [Internet-Einrichtung](https://docs.signal-cult.works/link/#internet-de).

Link creates a session key automatically on first use. Two Rack instances using the same profile already share it. For two computers, right-click SESSION on A and choose **Session key → Copy session key**. Transfer the key privately and copy it to B’s clipboard. On B choose **Session key → Paste session key** to replace B’s key. Leave **Custom passphrase** blank. No key generator is required.

**Rack 2** · [Polyphony](https://docs.signal-cult.works/link/#poly) · [Polyphonie auf Deutsch](https://docs.signal-cult.works/link/#poly-de) · [Test two computers on a LAN](https://docs.signal-cult.works/link/#lan) · [LAN-Test auf Deutsch](https://docs.signal-cult.works/link/#lan-de)

[LAN16 test patches for Signal Cult 2.1.4 (ZIP)](https://github.com/rewired/signal-cult-rack/releases/download/v2.1.4/SignalCultLink-2.1.4-LAN16.zip) · [English instructions](https://docs.signal-cult.works/link/#lan) · [Deutsche Anleitung](https://docs.signal-cult.works/link/#lan-de)

Extract the archive and open the matching PC A or PC B patch on each computer. The saved routes carry 16 channels each of CV, V/OCT, gates and triggers in both directions. Select a private adapter on each computer and share the key privately.

Use the same combined Signal Cult build and matching LAN16 patches on both computers. Select the adapter and share a session key before connecting. Enable Ableton Link separately for shared playback.

[← Signal Cult · All manuals and downloads](https://docs.signal-cult.works/)

**Combined beta** · Audio, Video and Link now ship together as **Signal Cult** (`SignalCult`). Install the combined package once. This directory contains the Link source and manual. Standalone builds are for development only.

Use the example patches from this revision. Earlier personal patches, presets and takes may need to be recreated. Keep a backup of your original files and the matching old builds.

**[Signal Cult](https://docs.signal-cult.works/)** · [Visual manual](https://docs.signal-cult.works/link/) · [Quick start](https://docs.signal-cult.works/link/#start)

The combined build targets Rack 2.6.6. Use the LAN16 pair from this revision on both computers.
Choose **Help → Open user folder** in Rack. Close Rack, place the packed `.vcvplugin` file in the folder matching your Rack build (`plugins-win-x64`, `plugins-lin-x64`, `plugins-mac-x64` or `plugins-mac-arm64`)
and reopen Rack. Signal exchange uses end-to-end encrypted, mutually
authenticated sessions (SCL2) and binds to `127.0.0.1` by default until you
explicitly choose a private LAN interface.

## Eight cables, up to 128 independent values

Each SEND input accepts 1–16 voices. Choose one type per jack. All eight inputs can carry independent bipolar CV at the same time. For example, combine sixteen slow modulation signals with [VCV Merge](https://library.vcvrack.com/Fundamental/Merge), feed one CV input and use [VCV Split](https://library.vcvrack.com/Fundamental/Split) after the matching RECEIVE output. Voice order is preserved. No MIDI, pitch conversion or scale quantization is involved.

SEND shows `POLY 16` and RECEIVE shows `CV x16` for that cable. Both follow width changes automatically. The light responds to any active voice. Muting preserves the live width and outputs zero on every voice. An unplugged source or lost connection leaves a single zero channel at a connected output. Removed voices are cleared. Triggers received while muted or disconnected are discarded.

For chords, use separate V/OCT and GATE cables in the same voice order. CV and pitch are limited to ±10 V per voice and sampled about every 8 ms. TRIG and GATE track edges per voice. Bursts may be shortened to bound playback queues. Use this for control signals, not audio.

## Live panels

[![Dark panels running in Rack](docs/dark.png)](https://docs.signal-cult.works/link/#tour)

[Light theme](docs/light.png) · [Disconnected source](docs/offline.png)

- [SESSION](https://docs.signal-cult.works/link/#session) (14 HP) — Click `LOC OFF` / `LAN OFF` to connect. When active, the header shows `LOC ON`, `LAN ON` or `LOCKED` and opens quick lock and disconnect actions. Click the display to rename the artist. The sixteen segments track the current beat, grouped into four bars. `LINK` shows `OFF` by default until Ableton Link LAN sync is enabled, or counts other Link peers when enabled. `RX` counts authenticated, encrypted remote artist connections. Choose Link accent from the SESSION context menu to set all three panels.
- [SEND](https://docs.signal-cult.works/link/#send) (12 HP) — Each of the eight inputs accepts up to 16 voices. Click the header display to name the bank. Click a row to
  edit its name or signal type. Mono inputs display volts, gate state
  or trigger activity. A short flash holds a trigger visible for 120 ms.
- [RECEIVE](https://docs.signal-cult.works/link/#receive) (12 HP) — Each of the eight outputs follows the source polyphony. Click a row to select artist, SEND and channel. ALL 8
  assigns a complete bank. Hover for full names. M locally forces one output
  to zero volts until MUTE is clicked again. Other listeners keep receiving.
  Muting a pitch signal sets pitch to 0 V and does not silence the oscillator.
  Mutes are saved per output. OFFLINE preserves the route while the source
  is absent.

## Try it

Use one SESSION in each Rack instance. Extra SESSION panels display MIRROR and follow
the first one. Removing the controller promotes the next mirror. Reconnecting keeps
the local tempo unless an active Ableton Link session supplies its own tempo.
SEND banks beyond the first 32 show LIMIT 32 until a slot opens. Bypassing SEND
releases its gates and clears its signals. Bypassing RECEIVE discards queued hits.
When exchanging CV or pitch with older versions, values beyond ±10 V are clipped.

On first run, Signal Cult Link generates
a 100-bit random Session Key. Storage uses DPAPI on Windows, Keychain on macOS and the Secret Service via libsecret on Linux
(never inside `.vcv` patches). By default it binds only to `127.0.0.1` so local
Rack instances connect securely without opening any LAN port.

To jam across a private LAN:

1. Right-click **SESSION → Network interface** and choose your private LAN adapter (RFC1918 / link-local only; `0.0.0.0` and public IPs are rejected).
2. Right-click **SESSION → Session key → Copy session key** on one machine, and **Paste session key** (or enter a shared 8–128 byte passphrase) on the other participants.
3. Click **LOC OFF / LAN OFF** (or **Connect encrypted session**) on each instance. Once your participants have joined, optionally enable **Lock session** to reject any new peers even if they know the key.
4. Add up to 32 **SEND** banks per artist. Right-click each to name it (e.g. Drums or Bass) and configure channels as `CV`, `TRIG`, `GATE` or `V/OCT`.
5. On another instance, right-click **RECEIVE** (or click `ALL 8` / any row) to assign an artist, SEND bank and channel.
6. Save each patch. Network connections always start disconnected after reopening, and session keys or network settings are never written into `.vcv` patch files.

### Key handling and trust

Use the generated key and share it privately. Copy puts plaintext on the system clipboard. Clear clipboard history after use. The stored key is associated with your user account. Programs running as that user can still read it. The interface and Link preference remain readable. The first launch migrates the earlier version 2 settings file in place. If recovery fails, the plugin stays disconnected and preserves the file. Close Rack, keep a private copy of that file, then move it out of the profile before restarting to create a fresh key.

All room members share one secret. Artist IDs are saved in patches and do not establish personal identity. Lock and Revoke apply only to artist IDs on this instance. Lists survive reconnects until reset or plugin unload. At 64 blocked IDs the session stays locked until you reset the lists. To remove someone from a room, disconnect everyone, generate a fresh key and share it only with remaining participants. Ableton Link is independent of the key, lock, peer filter and selected adapter.

### Identity and migration

Each SESSION and SEND stores a random identifier. RECEIVE saves artist ID,
SEND ID and channel index, along with names for offline display. Renaming or
reordering sources leaves routes intact. Duplicating a SEND in one patch
creates a fresh ID. Deleting a SEND and creating a new one with the same name
requires reassignment. Short ID fragments in menus distinguish repeated names.

When using one patch as a template on multiple computers, choose **New artist ID
for copied patch** on the offline SESSION of each copy and save it before
connecting. A second connection claiming the same identity is ignored.

## Security model and network limits

- **End-to-end encryption & mutual authentication (`SCL2`)**: All SEND/RECEIVE traffic runs over a dedicated length-framed TCP binary protocol using Windows CNG on Windows and OpenSSL libcrypto on macOS and Linux. Each connection performs an ephemeral **ECDH P-256** key exchange authenticated with a **PBKDF2-HMAC-SHA256** (100,000 iterations) room key derived from the Session Key, followed by **AES-256-GCM** encrypted frames with per-direction keys, monotonic 64-bit sequence nonces, and associated data binding.
- **Dedicated binary transport**: Unencrypted HTTP, OSCQuery and WebSocket endpoints have been removed. Unauthenticated probes and browser CSWSH attempts fail `ClientHello` MAC verification on the first 133 bytes and are disconnected with zero bytes returned.
- **Authenticated, interface-scoped discovery (`SCLD`)**: Discovery beacons (`239.255.77.77:53549`, TTL 1) are bound strictly to the chosen interface (`127.0.0.1` by default, or one selected private IPv4 adapter) and signed with HMAC-SHA256 using the room key. Unauthenticated or cross-subnet beacons are silently dropped without sending replies.
- **Session locking & peer revocation**: Enabling **Lock session** freezes membership to currently approved artists (allowing existing peers to reconnect while rejecting all new peers, even with the key). Individual peers can be revoked and disconnected immediately from **SESSION → Approved peers**.
- **Session keys stay out of patches.** Rack stores the bind address, Ableton Link setting and protected key or key reference in `SignalCultLink-security.json` in the Rack user folder. Link uses DPAPI on Windows, Keychain on macOS and Secret Service on Linux. SESSION patch data contains the artist identity and appearance. Connecting requires a local action.
- **Optional IPv4 allowlist**: Setting `SIGNAL_CULT_LINK_PEERS` (comma-separated exact IPv4 addresses) adds an extra IP filter on top of subnet scoping and cryptographic authentication.
- **DoS & hardware safety bounds**:
  - CV and V/OCT voltages are clamped to `±10 V` (non-finite values zeroed) on send, receive, and DSP output.
  - Trigger/gate catch-up queues are capped so rapid bursts cannot cause runaway firing.
  - Names and labels are UTF-8 validated with ASCII/C1 control characters and Unicode BiDi overrides stripped.
  - Inbound connections are capped (16 total, 4 per LAN IP / 8 on loopback) with automatic temporary penalties after repeated failed handshakes.
  - Per-artist discovery is capped at 32 SEND banks, 512 discovered sources total, and 1,024 including saved offline routes.

## Session transport and Ableton Link

- **Ableton Link LAN sync is OFF by default** (`LINK OFF` on SESSION) because the Ableton Link protocol itself uses unencrypted UDP multicast on the LAN. Your local clock, BPM, launch grid, RUN and RST still work locally without Ableton Link traffic. SCLD discovery still runs on the selected interface.
- To synchronize tempo and playback with Ableton Live or other Link-enabled peers on a trusted private LAN, explicitly enable **SESSION → Ableton Link LAN sync (Unencrypted UDP)**. An incoming tempo outside 20–300 BPM stops the local transport and disables sync for this run. Check the source before enabling sync again.
- RUN or a rising edge on its TRIG input starts playback at 1.1.1 on the chosen grid (`BEAT`, `BAR` or `PHRASE`). Press again to cancel `ARMED` or stop `PLAY`. Stop is immediate.
- RST or its TRIG input during playback returns to 1.1.1 on the next beat with at least 50 ms lead time. A stopped reset pulses RST without starting playback.

| Output | Behaviour |
| --- | --- |
| CLK | One 10 V pulse per quarter note |
| BAR | Pulse at beats 1, 5, 9 and 13 of the phrase |
| PHRASE | Pulse at the first beat of every 16-beat phrase |
| RUN | 10 V during local playback, 0 V while armed or stopped |
| RST | Pulse on launch, local entry and reset |
| PHASE | Beat ramp from 0 to just below 10 V, zero when inactive |

## Build and verification

Follow the [combined build instructions](../README.md#build) from the repository root. Build the [offline manuals](../README.md#local-manuals) separately. Run the Link tests below from `link/` with `RACK_DIR` set to the Rack SDK. On Windows, use MSYS2 MinGW64, MinGW Jansson and Rack Free 2.6.6.

On Linux and macOS, make dep downloads and verifies OpenSSL 3.5.10 and builds static libcrypto for the target. It requires curl, Perl, shasum, tar and a C++20 toolchain. Python 3 builds the manual. Linux loads libsecret-1.so.0 at runtime. If the desktop keyring is unavailable, protected settings cannot be saved or restored. The build never cleans dep/link, which contains the pinned Ableton Link and Asio sources.

- Run `make test-lan16 RACK_DIR=/path/to/Rack-SDK` for the headless Rack regressions and loopback tests. Put Rack Free on PATH on Windows. Set RACK_RUNTIME to the directory containing the matching libRack on macOS and Linux. Ableton Link LAN sync remains off for this target. Use `test-lan16-core` for the DSP, local clock and directory checks without network discovery.
- Run `make registry` to test SEND identity restoration, per-artist and global source limits, and IPv4 peer filtering without opening sockets.
- Run `make handshake` to verify Windows CNG crypto primitives (ECDH P-256, PBKDF2, AES-256-GCM tamper detection), CSWSH/wrong-key/forged-beacon rejection, voltage clamping, string sanitization, session locking and peer revocation.
- Run `make build/poly.exe && ./build/poly.exe` for full-width CV, mixed signals, dynamic widths, malformed records and reconnects. With the installed Rack runtime on PATH, run `make build/rack-poly.exe && ./build/rack-poly.exe` to test the SEND and RECEIVE DSP at 48 kHz.
- Run `make settings-test` for DPAPI persistence and migration. Run `make probes` for `pair.exe`, `multi.exe`, `transport.exe` and `process.exe` (run `tests/process.ps1` in an idle Link network).
- `tests/load.cpp` and `tests/panels.cpp` verify Rack module loading, patch JSON roundtrips (confirming no secrets are stored in patches) and UI rendering.

[GPL-3.0-or-later](LICENSE). See [third-party notices](NOTICES.md) for Ableton Link, Asio, OpenSSL, Rack artwork and LAN16 dependencies.
