# Combined Signal Cult releases

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Pages checks](PAGES.md)

Run these commands from the repository root on the Windows release machine.
Use Python 3.10 or later, Git with LFS, GitHub CLI authenticated as `rewired`,
PowerShell 7, Node, Chromium or Edge, FFmpeg with ffprobe, tar and zstd.
Use the local manual and landing page dependencies described in the Pages guide.
For this workspace, configure the current PowerShell session with

```powershell
$env:NODE_PATH = (Resolve-Path ../tools/browser-testing/node_modules).Path + ';' + (Resolve-Path ../tools/landing-build/node_modules).Path
$env:BROWSER_EXE = 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'
git submodule update --init --recursive
```

## Check CI without releasing

After pushing main, run `python tools/release_ci.py` at that commit. The command
waits for builds, requests missing workflows when necessary, verifies the eight
artifact archives and writes receipts under `build/ci/<sha>/`. It never tags,
publishes, installs or submits a Library update.

Rack always requires all four jobs on the target SHA. For Link desktop, prefer
the current run. If absent, inspect the last 30 successful main builds for a
first-parent ancestor with identical Git tree entries for all desktop inputs.
These include Rust sources, workspace configuration, native probes, submodule
pins, workflow, licenses, styling, brand assets and the packaged README. Keep
`DESKTOP_INPUTS` in tools/release_ci.py current whenever adding dependencies.
At the next version change prepare migrates the packaged download link once,
allowing later Rack bumps to leave the desktop inputs unchanged.

Require four successful jobs and four available archives from one run. Record
the source SHA, target SHA, input fingerprint, run URL and SHA-256 digests.
Recheck the source and artifact evidence before publication. If no eligible
build exists, request a new desktop matrix. Rehearsals remain read-only.

For main pushes and manual builds, ci-capacity.yml requests only failed jobs
when every unsuccessful job lacked a runner, executed no steps and has the
GitHub hosted-runner allocation annotation. The limit is four total attempts.
The local CI monitor waits two minutes for the handler before checking again
and acting as a fallback. Build errors, timeouts, user cancellations and
superseded commits require review.

## Rehearse the current main commit

```powershell
python tools/release.py rehearse --head
```

Run on Windows from a clean tracked checkout of the pushed main commit.
The version comes from plugin.json. A tag is optional and may point to an older
commit. Use this command without a version or a reference directory. It checks
the release notes and README, source, submodules and LFS, then rebuilds all
manuals and examples while collecting verified CI archives. It can wait for an
existing run, including up to three minutes for GitHub to restart a confirmed
runner allocation failure. If a required build is missing, use the separate CI
command above.

The rehearsal verifies packages and licenses, stages a temporary Pages tree and
rechecks the evidence. It copies all assets to a local draft and checks them
against the release notes, checksums and commit. The real Windows installer runs
against a disposable profile seeded with a previous plugin and test settings.
It checks the installed files, backup and preserved settings, then removes the
test profile. The active Rack profile and current release candidate stay intact.
When the public latest release has the same version, read-only browser checks
also exercise the existing site. Local Pages checks always run.

Each invocation creates a fresh `build/releases/rehearsal-head/<short-sha>-*/`.
Inspect `timing.json` for progress, `site-plan.json` for proposed changes,
`simulated-release.json` and `test-install.json` for receipts, and `result.json`
for a successful run. Use `elapsed_seconds` for wall time. The parallel stage
overlaps CI collection with rendering and QA. It includes any wait for ongoing
jobs and excludes time spent on builds completed before the command started.
Real network uploads and deployment delays are outside the measurement.
The command never pushes, tags, dispatches CI, posts to the Library or publishes.

## Rehearse a published version

```powershell
python tools/release.py rehearse 2.2.0
```

This command reads the existing tag, GitHub source, pinned dependencies, main
builds, downloads and published site. It exports the tag into an isolated folder,
checks the packages, builds the manuals, prepares the release notes and stages a
temporary Pages index. It cannot dispatch a build, activate a release candidate,
push, publish, install or comment. It leaves the active Pages preview alone.

Use `--reference PATH` for a directory containing all original release assets,
including SHA256SUMS.txt. The command checks those files against GitHub digests
before comparing them. It reports byte matches separately from equivalent ZIP
contents and WebM packets. A changed executable or patch fails the comparison.
When GitHub removes the CI artifacts, a first rehearsal may no longer be possible.
Keep verified receipts and artifacts under `build/releases/rehearsal/<sha>/`.
A fresh measurement requires a new cache directory. A repeat measures reuse.

## Prepare a new candidate

Review the release scope, compatibility, examples, screenshots and migrations.
Commit the reviewed source and English documentation on main. Include the
heading `## What's new in 2.2.1` in README.md and a nonempty `## 2.2.1 (unreleased)`
or `## 2.2.1` entry in CHANGELOG.md. Replace the example version throughout.
Review all local commits ahead of origin/main before authorizing a push.
Keep unrelated changes out of main. Untracked files are excluded.

```powershell
python tools/release.py prepare 2.2.1
python tools/release.py status
```

**Prepare commits and pushes main.** It checks the account, origin, tag,
submodules, LFS, manifest, links and patches. It updates the root version,
current Link download references, release headings and landing page. It verifies
the pushed SHA and starts local generation alongside the Rack and Link desktop
workflows. If path filtering skipped a required workflow, it applies the CI
checks above and confirms the current head before requesting a fresh build.
A tag does not trigger a second combined build. Patchport remains independent.

The local exporter uses the web and offline builders from tools/local_manuals.py
and the product packagers. The Pages checks exercise six manuals at 390 and
1440 px, including full offline marker checks, the tour, links and bookmarks.
Keep panel, patch and actual Rack interaction checks in the development review.
Set SC_BUILD_JOBS and SC_PAGES_JOBS to reduce the default three product workers
and four browser workers on smaller machines.

Inspect `build/releases/candidate/<sha>/`, especially notes.md, site-plan.json,
assets/SHA256SUMS.txt and result.json. The latter records CI URLs, timings,
source and artifact hashes. Fix source errors in Git and prepare the new SHA.
For a transient CI failure, rerun failed jobs on the same SHA before continuing.

```powershell
python tools/release.py resume
```

Resume rechecks main and CI, reuses verified downloads and local results, and
reassembles the candidate. It stops before publication. Do not edit generated
files. Run one release command at a time, except for status.

## Publish and install

Only after explicit release authorization, use

```powershell
python tools/release.py publish 2.2.1
```

Publish checks the candidate again and fills missing assets in a matching draft.
It refuses conflicting uploads. After checking the public tag, description,
latest release and all asset digests, it appends the checked site to
published-site and verifies live files, downloads and redirects. A failed
delivery can be retried with the same publish command. Keep the candidate
unchanged. Never force-push the site or replace published assets on a retry.

Close Rack for the automatic Windows installation. The installer backs up the
previous combined and retired folders in %LOCALAPPDATA%/Rack2/Backups. If Rack
was open, close it and run `python tools/release.py install 2.2.1` to complete
only that step. Verify the reported backup and installed version.

## Submit to the VCV Library

Only for a separately requested Library update, run
`python tools/release.py library 2.2.1`. It checks the published source and
four Rack builds, the Library manifest, the account, issue title and prior
comments. It posts at most one combined update to VCVRack/library#1083 and
reads the result back. Report the permalink and pending review. Keep Patchport
out of this submission.

## Public downloads

Publish exactly 12 assets. Start the notes with a platform table linking the
four Rack packages and four optional Link Desktop archives. Link the Audio,
Video and Link LAN16 ZIPs, online manuals and SHA256SUMS.txt below the table.
Keep migration warnings visible and list the included manuals and preset.
Rebuild and check the offline manuals inside each extracted ZIP. Keep the
Audio files together for local navigation. Never upload standalone HTML
manuals. Check that the checksum file covers exactly the other 11 assets
and that every direct link resolves to the corresponding tagged asset.

## Reproducible ZIP downloads

Use `ReleaseZip` from `shared/kit/docs/reproducible_zip.py` for example bundles,
embedded manual downloads and the Windows desktop archive. Keep entry order
stable and sort discovered paths by POSIX name. Entries use 1980-01-01 at
midnight, the first ZIP date, and regular file mode 0644. The builder leaves
source files untouched. Compact WebM files use deterministic container metadata.

Compare SHA-256 digests of two clean builds using the same inputs, CI binaries
and toolchain. Check the embedded LAN16 download and SHA256SUMS.txt as well.
Older published archives retain their original bytes and checksums.

## Test the automation

Run `python -m unittest discover -s tools -p "test*.py"` and actionlint after
workflow changes. A rehearsal measures local work with existing CI artifacts.
Record cold and warm runner times from real builds separately.
