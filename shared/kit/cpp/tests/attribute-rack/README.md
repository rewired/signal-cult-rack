# Attribute control probe

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/)

Build in this directory with MSYS2 MinGW64 and the Windows Rack 2.6.6 SDK.

```sh
make RACK_DIR=/path/to/Rack-SDK all
```

Run `./run.ps1 -RackHome 'D:\Program Files\VCV'` from PowerShell. Each run creates an isolated
Rack profile under runs/ and loads a single test fixture. Keep this test plugin out of release packages.
The process exits after testing both themes, both edit layers and disconnected or 2.5 V loopback CV.
The runner stops its own test process after 30 seconds if Rack fails to finish.

Read probe.txt for native widget event results. The eight 360 × 760 RGBA captures use bottom-up row
order. File indices encode ATTR in bit 0, connected CV in bit 1 and dark panels in bit 2.
The probe dispatches Rack events directly. It does not test physical mouse input or MIDI controllers.
