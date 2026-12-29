# Signal Cult Link desktop · Internet sessions (experimental)

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Link manual](https://docs.signal-cult.works/link/)

Download the optional `SignalCultLink-<version>-Desktop` archive for your platform from the [latest combined release](https://github.com/rewired/signal-cult-rack/releases/latest). Extract the archive and run Signal Cult Link alongside Rack. Keep the application outside the Rack plugins folder. The separate `sc-link` executable is the command-line interface.

## Start a session

1. Run one Rack instance and one desktop bridge per computer. In SESSION select localhost (127.0.0.1) and switch to **LOC ON**. Copy the generated session key. Guests should save their previous key privately before replacing it with the key shared by the host. Leave Custom passphrase empty.
2. **WebRTC** is the default. Choose Host, enter the trusted signaling URL, the private host token and the Rack key. Click Start session. Once Listening appears, send guests the URL and Rack key privately. Never share the host token. Guests choose Join with the same URL and Rack key. A sleeping server may take a minute to start. If a guest arrives before the host, retry Join.
3. **Direct TCP** works independently. Select Direct TCP on both computers. Hosts listen on all IPv4 interfaces on TCP 53550. For an Internet connection behind IPv4 NAT, forward just that TCP port to the host and permit it for the bridge. Guests enter the host address or DNS name, optionally with a port. No guest forwarding is required.
4. Check TX and RX. They count open streams, not musicians or active cables. Send a slow LFO through SEND and select the remote bank in RECEIVE. Check on a scope, then swap roles. Guests exchange signals with the host only.
5. Stop or disconnect in the app. Close the window to clear the key fields. Restart the bridge after changing SESSION settings or restarting Rack.

Never forward UDP 53549 or the dynamic TCP ports used by Rack. With WebRTC, neither player needs router forwarding. Both need outbound WSS and UDP. This build supports TURN over UDP only. It cannot guarantee connectivity on networks that block UDP. Direct TCP is an explicit choice, never an automatic fallback.

## Free signaling test

There is no bundled public service. The operator can create one [Render Free web service](https://render.com/docs/free) with the Blueprint at link/internet/render.yaml on main. Set the Blueprint path explicitly. Use one instance because waiting hosts are held in memory. The Blueprint disables automatic redeploys. The service uses Render’s PORT and TLS termination. No database or domain is needed. Copy SC_HOST_TOKEN from the private environment settings and use the service URL with wss:// in place of https://. Never paste the host token into an untrusted service.

The default uses STUN for direct connections only. A network that requires relaying needs one of these options:

- For [Cloudflare Realtime TURN](https://developers.cloudflare.com/realtime/turn/generate-credentials/), set TURN_KEY_ID and TURN_KEY_API_TOKEN on the signaling service and redeploy. Only the server holds these credentials. Each peer receives temporary credentials valid for two hours. Rejoin to obtain fresh credentials. Check the provider's shared free allowance and billing before enabling relaying.
- For coturn set SC_TURN_ADDR to the public hostname and port, e.g. turn.example.org:3478, and SC_TURN_SECRET to a separate random shared secret of at least 32 characters. Use coturn REST authentication with the same secret, a realm, quotas, restrictions on local/private peer addresses and a bounded UDP relay range. Temporary credentials last one hour. Never reuse the host token.

For a VPS, use the [operator guide](ops/OPERATIONS.md) for individual host credentials, trusted proxy configuration, local monitoring and update checks. Run sc-signal unprivileged. Leave PORT unset so the listener stays on 127.0.0.1:8787. Reverse proxy WSS on TCP 443 to this listener. If running coturn locally, permit its configured UDP listener and relay range on the VPS. Do not expose port 8787 or use plaintext WebSockets remotely.

## Protocol and limits

The broker matches a waiting host to a guest via a room identifier derived from the generated Rack key. It sees network metadata, including candidate addresses, and forwards authenticated session descriptions. It never needs the Rack key or Rack signal payloads. Treat the signaling service as trusted. Use a fresh generated key for each private group. The broker limits concurrent sockets and connection attempts per IP. File-based keys support individual host revocation. Deploy the optional monitoring tools separately. Billing controls remain outside the broker.

Two reliable ordered WebRTC DataChannels carry the existing encrypted SCL2 streams. The host can serve up to eight guests, subject to Rack limits. No Ableton Link clock sync, audio or video transport. No guaranteed latency.

The CLI supports sc-link host, sc-link host 127.0.0.1:53550, sc-link join HOST[:port], sc-link rtc-host wss://SERVER and sc-link rtc-join wss://SERVER. Set SC_HOST_TOKEN in the host environment for rtc-host. The CLI reads Rack keys from the prompt or standard input.

## Desktop test builds

Extract the Windows ZIP or unpack the tar.gz inside the macOS and Linux artifacts with tar -xzf. The same Host and Join controls are available on all platforms.

- Windows x64 uses SignalCultLink.exe and Microsoft Edge WebView2.
- macOS builds are separate for Apple Silicon and Intel. Open Signal Cult Link.app. Test builds are ad hoc signed and not notarized. If Gatekeeper blocks a downloaded build, build from source on your Mac.
- Linux x64 targets Ubuntu 24.04 with GTK 3 and WebKitGTK 4.1. Install libwebkit2gtk-4.1-0 and run ./SignalCultLink from the extracted directory.

## Development

On macOS install jansson, pkgconf and openssl@3 with Homebrew for the C++ test. On Ubuntu install libgtk-3-dev, libwebkit2gtk-4.1-dev, libjansson-dev, libssl-dev and pkg-config. Use current stable Rust. Run bash check.sh for the Unix engine test. Run the desktop executable with --smoke-test to check a round trip through the native web view and exit. On headless Linux prefix the command with xvfb-run -a.


Run cargo build --release --locked. The Windows binaries are SignalCultLink.exe (desktop) and sc-link.exe (terminal). Set NODE_PATH to the workspace tools/browser-testing/node_modules and run node check-ui.cjs for the Edge layout and interaction tests. Run cargo test --locked for authentication. With MinGW g++ and Jansson on PATH, run ./check.ps1 from PowerShell for the two-engine loopback test. It builds a test copy of network.cpp with separate discovery ports and disables the clock in the probe.

## Later ideas

Consider a measured jitter buffer, scheduled transport, optional monitoring, talkback, video preview and browser controls.
