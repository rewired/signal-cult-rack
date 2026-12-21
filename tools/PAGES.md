# Local Pages preview

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-vcv/) · [Repository guide](../README.md)

Run these commands at the monorepo root. The preview and dry run work without Pages credentials. No command pushes, dispatches Actions, changes Pages settings or deploys a site.

## Build and inspect

Use Python 3.10+ with Pillow, Git with LFS, tar, FFmpeg, GNU C++20, Node.js 20+ and Playwright with Chromium. Check that the Python interpreter with Pillow comes before any Python bundled with the compiler. Set NODE_PATH for an external Playwright installation and BROWSER_EXE for a system Chrome or Edge. On Windows, use python -X utf8 if the console cannot print Unicode.

For example, set these variables in the current PowerShell session if the dependencies are outside the normal search path. Adjust the locations to match your installation. Keep your regular Python first.

~~~powershell
$env:Path = "C:\Python310;D:\msys64\mingw64\bin;$env:Path"
$env:NODE_PATH = "$HOME\.cache\codex-runtimes\codex-primary-runtime\dependencies\node\node_modules"
$env:BROWSER_EXE = "C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
~~~

~~~sh
git rev-parse HEAD
python tools/pages.py build
python tools/pages.py preview
~~~

Open [the preview](http://127.0.0.1:8765/signal-cult-vcv/). Use --port to select a different local port. Stop with Ctrl+C. A running server stays on its original snapshot. Restart it after a new build.

The default source is committed HEAD. Uncommitted manual edits are excluded. Use a full, trusted SHA to select another revision. The build executes local generator code from that revision. For revisions predating combined mode it uses the local copies of tools/local_manuals.py and shared/build_site.py. Their SHA-256 values are recorded separately. Fetch missing LFS objects for the chosen revision with git lfs fetch origin followed by its SHA. Enable LFS smudging for git archive.

~~~sh
python tools/pages.py build --ref <full-source-sha>
python tools/pages.py check
python tools/pages.py publish --dry-run
~~~

### Video capture sources

Run `git lfs pull` at the monorepo root before editing. The [capture directory](../video/docs/captures/) stores each PNG, WebP and WebM as its own Git LFS object. Git tracks TXT, TSV and JSON metadata directly. Replace individual assets there. No archive step is required.

1. Run `python tools/local_manuals.py --check video` to test the working files locally.
2. Review `git status --short -- video/docs/captures` and stage the intended files. Check `git lfs status` and commit the reviewed changes.
3. Build the committed revision with `python tools/pages.py build`, then run `python tools/pages.py check`. The export verifies each media file against its LFS object ID and rejects captures added as ordinary Git blobs. Earlier revisions still use their own archived capture sources.
4. Push the corresponding LFS objects with the commit when sharing the revision. Publish only the assembled site. Keep source captures and their metadata out of the Pages payload.

### Snapshot layout

The build exports to a fresh ignored build/pages/<revision>-<random>/src directory, checks all LFS hashes, runs the standard generators and synchronizes the landing files inside the export. Only a complete web assembly replaces build/pages/current.txt. Keep sufficient disk space for the source, media, offline editions, assembled site and temporary tar per run. Previous runs remain available.

- Use build --web-only for a quick combined preview. Use build --offline-only to generate standalone files in a new export without changing the selected preview. Full QA needs both formats in one build.
- For uncommitted authoring work, the existing python tools/local_manuals.py --check still builds and checks separate products in the working directory. It also accepts product names. Use --web-only or --offline-only without --check for a partial build.
- The combined site uses the project prefix from [products.json](../shared/kit/docs/products.json) and one directory per product ID. Only the combined web output remaps existing Pages URLs. The landing generator omits its historical link/ redirect in combined mode. Offline Audio navigation stays relative. GitHub release links, plugin manifests, examples and the historical LAN16 UUID namespace remain unchanged.

## Local verification

Run python tools/test_pages.py for quick negative tests. The full check starts a separate loopback server and uses Playwright. Set SC_PAGES_JOBS=1 on memory-constrained machines. The default runs up to four independent checks.

The crawl retrieves every payload file, verifies its MIME type and SHA-256, follows local navigation and tests the project 404, mobile menus, query strings, chapter and marker links. The shared manual checks and product tests cover both formats at 390 and 1440 px, with additional layout widths. The legacy routes below are simulated by the preview server. GitHub Pages does not provide these redirects automatically.

| Old site path | Combined path below /signal-cult-vcv/ |
| --- | --- |
| /signal-cult-audio-vcv/drift/#lab | audio/drift/#lab |
| /signal-cult-audio-vcv/filtercult/#lab | audio/filtercult/#lab |
| /signal-cult-audio-vcv/plate/ | audio/#plate |
| /signal-cult-video-vcv/#FormatMaster/12 | video/#FormatMaster/12 |
| /signal-cult-link-vcv/?from=rack#start-de | link/?from=rack#start-de |
| /signal-cult-vst3-vcv/#drums | patchport/#drums |

Link normalizes #start-de to #start after selecting German. External release downloads and historical hashed assets on live sites require a separate online inventory before cutover.

## Read the results

Each run directory holds the following files.

| Path | Purpose |
| --- | --- |
| site/ | Complete static payload, including 404.html |
| src/ | Isolated generators, component outputs and offline files. Keep private. |
| source.json | Source SHA, driver hashes, versions and build mode |
| manifest.json | Relative paths, byte counts and SHA-256 values |
| manuals.log and crawl.log | Browser and HTTP results |
| qa.json | Gate status, test input hashes, checks and size breakdown |
| dry-run.json | Local tar verification, manifest digest, changed paths and estimated new content bytes |

The dry run verifies the selected snapshot against QA, creates a temporary tar, reads back every entry and discards the tar. To compare with the last verified deployment, add --baseline <previous-manifest.json> to publish --dry-run. Without a baseline the report treats the entire site as new. Unique bytes exclude identical file content and do not predict Git pack compression or visitor bandwidth.

## Rehearse the initial cutover locally

Keep the five deployed github-pages.zip artifacts outside the source repository. For each host, use a subdirectory named after its repository. Record the archive SHA-256 in archive.sha256, the successful deployment first in deployments.json and the complete uncompressed file inventory in manifest.json. Verify every live URL against that inventory. Save the original Pages settings, release inventories and checksums alongside the artifacts. Refresh this backup before cutover if any deployment changed.

Use the job directory of a full build with an explicit source SHA, passing QA and a verified dry run.

~~~sh
python tools/prepare_pages.py <job-directory> <backup-directory>
node tools/check_delivery.cjs <job-directory> <delivery-directory>
~~~

The first command prints a new delivery directory. Its host.git is an isolated bare repository without a remote. The local published-site branch contains the original landing deployment followed by the candidate. Both commits are read back and checked against the file manifests. Each child folder contains a forwarding snapshot with its historical files preserved. The second command intercepts browser requests locally, compares historical manual anchors and tests the forwarding documents at both widths. Keep originals/, host.git and reports private. Never publish the whole delivery directory.

This is an initial staging rehearsal. After cutover, append new verified snapshots to the existing branch. Keep its previous commit and inventory digest for rollback. Never replace a live branch with an unrelated rehearsal history.

## Pre-publication checks

After explicit authorization to share a reviewed source revision, verify that the remote source branch contains that exact SHA. Confirm the Git LFS upload with an independent fresh clone from GitHub using an empty LFS store. Check out the selected SHA, initialize source submodules recursively, run git lfs pull and git lfs fsck --objects HEAD, and verify the working tree is clean. Repeat the local build, check and dry run at that SHA. Compare the web manifest with the reviewed candidate. A local clone alone cannot certify remote LFS availability. Stop on any missing media or unexpected differences.

The inactive [workflow template](publish-local.yml) belongs only on the trusted main branch of the public landing repository after approval. It fetches the published-site ref alone, checks the exact tip and Git inventory digest, then uploads one static archive. For a rollback select the recorded ancestor and its matching digest and enable rollback. Use the publishedSite and inventory fields in delivery.json for normal delivery and rollback and rollbackInventory for recovery. The Git inventory digest covers the raw output of git ls-tree -rz at the selected commit. It differs from the JSON file manifest digest. Restrict changes to both branches and limit the github-pages environment to trusted main.

## Delivery after approval

1. Capture the deployed files and settings for all five sites. Keep a restorable copy, the previous known-good generated commit and the deployment manifests. Confirm the full public source SHA and reviewed tooling before building a clean candidate.
2. Keep the existing landing host. Disable competing generation workflows before touching their triggers. Commit only site/ contents to a dedicated generated branch, preserving its history. Measure Git growth for each release. Consider artifact transfer if media changes make history too large.
3. Dispatch a reviewed manual workflow from trusted main with the exact generated commit. Validate its branch provenance and digest, disable submodules for the static payload, avoid executing payload files, upload one artifact and serialize deployments. Keep normal source checkout rules for software CI. All rendering, transcoding and browser checks stay local.
4. Verify the combined site online before changing child entry points. Keep historical files and release downloads available. Add static forwarding pages with visible fallback links that preserve path, query and fragment. Test old and new addresses from the workstation.
5. For rollback, redeploy the last verified site commit and restore the old child entry pages. Recheck both directions. Keep all repositories available.
