# Signal Cult Link Internet MVP

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/) · [Link manual](https://rewired.github.io/signal-cult-rack/link/)

Use one Rack instance and one copy of SignalCultLink.exe on each Windows PC. The desktop window uses the Microsoft Edge WebView2 Runtime. The host plays too. Each guest exchanges signals directly with the host. Guests cannot see one another.

1. In Rack, use SESSION, SEND and RECEIVE. Copy the generated session key from the SESSION context menu. Share it privately with trusted players. Guests should save their previous key privately before replacing it with the host key. Leave Custom passphrase empty.
2. Select localhost (127.0.0.1) and switch SESSION to LOC ON on both machines.
3. Open SignalCultLink.exe on the host. Choose Host, paste the key and click Start session. Wait for Listening. The default listener uses all IPv4 interfaces on TCP 53550.
4. Guests choose Join, enter the reachable host IP or DNS name, paste the same key and click Join session. On a LAN use the host LAN address. Over the internet the host needs an accessible TCP port, typically a router forward and firewall permission for this app. Carrier-grade NAT can prevent inbound access. Leave Rack discovery local.
5. Check TX and RX. These count open outbound and inbound bridge streams, not musicians or active cables. Patch a slow LFO into SEND, select the remote bank in RECEIVE and check the output on a scope. Repeat in reverse. Click Stop session or Disconnect to close the bridge. Close the window to clear the key field. Restart the bridge after changing SESSION settings or restarting Rack.

The separate sc-link.exe command-line utility accepts sc-link host, sc-link host 127.0.0.1:53550 and sc-link join HOST[:port]. Keys are read from the prompt or standard input.

## Scope

Experimental build for trusted private sessions. The bridge verifies the shared key before forwarding Rack's SCL2 streams. Everyone with the key has the same access. Use a fresh generated key for the group. The bridge has no user accounts or individual revocation. TCP delays can affect timing. No Ableton Link clock sync, audio or video transport.

## Development

Run cargo build --release --locked. The Windows binaries are SignalCultLink.exe (desktop) and sc-link.exe (terminal). Set NODE_PATH to the workspace tools/browser-testing/node_modules and run node check-ui.cjs for the Edge layout and interaction tests. Run cargo test --locked for authentication. With MinGW g++ and Jansson on PATH, run ./check.ps1 from PowerShell for the two-engine loopback test. It builds a test copy of network.cpp with separate discovery ports and disables the clock in the probe.

## Later ideas

Consider WebRTC and TURN for hosts without an accessible port, a measured jitter buffer and scheduled transport, then optional audio monitoring, talkback, video preview and browser controls.
