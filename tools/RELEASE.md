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
workflows. If path filtering skipped either workflow, it requests that workflow
on main after checking the head. All eight jobs must succeed on the same SHA.
A tag does not trigger a second combined build. Patchport remains independent.

The local exporter uses the web and offline builders from tools/local_manuals.py
and the product packagers. The Pages checks exercise five manuals at 390 and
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

## Test the automation

Run `python -m unittest discover -s tools -p "test*.py"` and actionlint after
workflow changes. A rehearsal measures local work with existing CI artifacts.
Record cold and warm runner times from real builds separately.
