# Running Signal Cult in VCV Rack Free

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-vcv/) · [Run the workflow](https://github.com/rewired/signal-cult-vcv/actions/workflows/rack.yml)

Select **Run workflow** on main to test Linux x64, macOS Intel and macOS Apple Silicon. Changes to `.github/rack/` or the workflow on main also trigger a run. Each job downloads Rack Free 2.6.6 and its SDK and checks their SHA-256 digests. The driver is a temporary plugin built on the runner. Run this workflow on disposable runners only.

## Reading the results

Download the platform's `rack-test-*` artifact within 14 days. Audio and Link use published packages throughout. The Video build depends on the platform and phase.

| Phase | Linux x64 | macOS Intel and Apple Silicon |
| --- | --- | --- |
| Live signals | Published Video | Video candidate with software GL patch |
| Panel previews | Video candidate | Video candidate with software GL patch |

The Video candidate is pinned in [rack.yml](workflows/rack.yml). It fixes a duplicate input assertion when creating previews without a live module. On macOS, the workflow additionally applies [software-gl.patch](rack/software-gl.patch) to the temporary source checkout. This enables per-pass shader compilation for Pattern, Preview, Grade and Blend. The [original run](https://github.com/rewired/signal-cult-vcv/actions/runs/50608990816) with published Video exceeded the live test timeout on the hosted Macs. A passing candidate test does not certify the published Video package.

1. **Live signals** use the builds above. Published packages are pinned in [packages.sha256](rack/packages.sha256). Two Rack processes run in separate profiles on one machine. The driver connects modules in memory and operates Link through the session and routing menus. Both processes must count at least three Drift clock edges, measure over 10,000 non-silent Filter Cult samples from a 220 Hz input with no non-finite output, and receive over 4,096 matching Link samples. A sends +3.75 V and B sends −2.25 V. See `A/passed.txt` and `B/passed.txt`. The driver reads the Monitor texture before and after a Pattern change. Inspect `rings.png` and `stripes.png` for visual correctness. The automatic check measures contrast and change.
2. **Panel previews** run after the live test. Rack renders the panels with `-t 1`. Every module in each manifest must produce a PNG with sufficient height and contrast. The PNGs are grouped by plugin slug. This phase also runs after a live test failure.

Read the Rack logs and console files for each phase. Keep profile directories and keychain data out of artifacts. For a new release, update the filenames and digests for all three architectures and review the separate Video checkout before interpreting preview results.

## Coverage limits

Linux runs under Xvfb with Mesa software rendering. On hosted Macs the test plugin retries unavailable NSOpenGL pixel formats using Apple's software renderer inside the Rack process. This does not change the distributed binaries. These tests do not establish hardware GPU performance, audio interface behavior, network interoperability across machines, or full functional coverage of every module.
