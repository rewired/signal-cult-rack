# Running Signal Cult in VCV Rack Free

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Signal Cult Rack workflow](https://github.com/rewired/signal-cult-rack/actions/workflows/plugin.yml)

## Package checks

The combined workflow tests the newly built SignalCult archive in Rack Free 2.6.6 before uploading it. Main, release branches, pull requests and manual runs cover Windows x64, Linux x64 and both macOS architectures. Other development branch pushes cover Windows x64 and Linux x64.

On Windows the workflow uses native Python with Pillow and 7-Zip, plus MSYS2 MINGW64 for the Rack SDK build. The driver checks the SHA-256 digests in [run.py](rack/run.py) before extracting the VCV installer and the two Mesa OpenGL libraries in a temporary directory. It uses llvmpipe for software rendering. No system-wide installation is needed. The test driver and Mesa libraries stay outside the plugin archive.

Run on disposable runners only. The same Rack runtime runs the native Drift, Filter Rite and LAN16 checks. The integration step must pass the live measurements, panel checks and clean process exits. Each successful job uploads its package as `SignalCult-<arch>` and its test evidence as `rack-test-<arch>`.

## Reading the results

Download each rack-test-* artifact within 14 days. The file packages.sha256 identifies the inputs. In a plugin workflow tested.sha256 identifies the archive under review.

1. **Live signals** use the same packages as the preview checks. Linux and macOS run two Rack processes in separate profiles on one machine. On Windows a second standalone Rack process exits at startup. The packaged plugin runs as A and the native LAN16 test process runs a separate Link engine as B. The Windows peer sends its response only after receiving the expected voltage from A. The driver connects modules in memory and operates Link through the session and routing menus. Each Rack process must count at least three Drift clock edges, measure over 10,000 non-silent Filter Rite samples from a 220 Hz input with no non-finite output, and receive over 4,096 matching Link samples. A sends +3.75 V and B sends −2.25 V. See `A/passed.txt` and `B/passed.txt`. The driver reads the Monitor texture before and after a Pattern change. Inspect `rings.png` and `stripes.png` for visual correctness. The automatic check measures contrast and change.
2. **Panel previews** run after the live test. Rack renders the panels with `-t 1`. Every module in each manifest must produce a PNG with sufficient height and contrast. The PNGs are grouped by plugin slug. This phase also runs after a live test failure.

Read the Rack logs and console files for each phase. Keep profile directories and keychain data out of artifacts.

## Coverage limits

Linux runs under Xvfb with Mesa software rendering. On hosted Macs the test plugin retries unavailable NSOpenGL pixel formats using Apple's software renderer inside the Rack process. This does not change the distributed binaries. These tests do not establish hardware GPU performance, audio interface behavior, network interoperability across machines, or full functional coverage of every module.
