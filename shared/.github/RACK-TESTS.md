# Running Signal Cult in VCV Rack Free

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/) · [Run the workflow](https://github.com/rewired/signal-cult-vcv/actions/workflows/rack.yml)

## Release checks

The Audio, Video and Link plugin workflows run on main, pull requests, version tags and manual dispatch. The native job runs Rack Free 2.6.6 on Linux x64 and both macOS architectures before uploading the plugin. Each job tests its own freshly built archive from dist. The other two plugins provide the rest of the test setup. Audio and Link references are pinned by digest in [packages.sha256](rack/packages.sha256). The Video reference is built from the commit pinned in [action.yml](rack/action.yml). A Video job always uses its own archive. No patches are applied during testing.

Before publishing, use the **verified-plugins** artifact from the successful run for the release commit. The verification job waits for all three native tests and the Windows build and tests. It checks each native archive against the hash of the package copied into the test profile. The artifact contains all four archives and SHA256SUMS.txt for those archives. Regenerate the release checksum list after adding manuals and other assets. Publication remains manual. Windows has build and unit checks only.

Use [Run workflow](https://github.com/rewired/signal-cult-vcv/actions/workflows/rack.yml) here to test the three pinned references together. This standalone run also exercises changes to the test harness. Run on disposable runners only.

## Reading the results

Download each rack-test-* artifact within 14 days. The file packages.sha256 identifies the inputs. In a plugin workflow tested.sha256 identifies the archive under review.

1. **Live signals** use the same packages as the preview checks. Two Rack processes run in separate profiles on one machine. The driver connects modules in memory and operates Link through the session and routing menus. Both processes must count at least three Drift clock edges, measure over 10,000 non-silent Filter Cult samples from a 220 Hz input with no non-finite output, and receive over 4,096 matching Link samples. A sends +3.75 V and B sends −2.25 V. See `A/passed.txt` and `B/passed.txt`. The driver reads the Monitor texture before and after a Pattern change. Inspect `rings.png` and `stripes.png` for visual correctness. The automatic check measures contrast and change.
2. **Panel previews** run after the live test. Rack renders the panels with `-t 1`. Every module in each manifest must produce a PNG with sufficient height and contrast. The PNGs are grouped by plugin slug. This phase also runs after a live test failure.

Read the Rack logs and console files for each phase. Keep profile directories and keychain data out of artifacts. To update reference versions, update all three platform hashes or the Video commit, then pin the new shared revision in consumers.

## Coverage limits

Linux runs under Xvfb with Mesa software rendering. On hosted Macs the test plugin retries unavailable NSOpenGL pixel formats using Apple's software renderer inside the Rack process. This does not change the distributed binaries. These tests do not establish hardware GPU performance, audio interface behavior, network interoperability across machines, or full functional coverage of every module.
