# Local Pages preview

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Repository guide](../README.md)

Run these commands at the monorepo root. The preview and dry run work without Pages credentials. No command pushes, dispatches Actions, changes Pages settings or deploys a site.

## Build and inspect

Use Python 3.10+ with Pillow and markdown-it-py 3.0.0, Git with LFS, tar, FFmpeg, GNU C++20, Node.js 20+ and Playwright with Chromium. Check that the Python interpreter with Pillow comes before any Python bundled with the compiler. Set NODE_PATH for an external Playwright installation and BROWSER_EXE for a system Chrome or Edge. On Windows, use python -X utf8 if the console cannot print Unicode.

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

Open [the preview](http://127.0.0.1:8765/). Use --port to select a different local port. Stop with Ctrl+C. A running server stays on its original snapshot. Restart it after a new build.

The default source is committed HEAD. Uncommitted manual edits are excluded. Use a full, trusted SHA to select another revision. The build executes local generator code from that revision. For revisions predating combined mode it uses the local copies of tools/local_manuals.py and shared/build_site.py. Their SHA-256 values are recorded separately. Fetch missing LFS objects for the chosen revision with git lfs fetch origin followed by its SHA. Enable LFS smudging for git archive.

~~~sh
python tools/pages.py build --ref <full-source-sha>
python tools/pages.py check
python tools/pages.py publish --dry-run
~~~

### Module shortcuts on the main website

A combined build writes `module-shortcuts.caddy` beside the job's `manifest.json`, outside the public directory. The file contains exact HTTP 302 routes for the main website. For example, `/audio/drift.html?from=rack` points to the Drift manual at `/audio/drift/?from=rack#all` on the documentation host. Import the file inside the main site's Caddy block only during a separately authorized deployment. Check the target manual revision before deploying. Building the file never contacts the server. Keep the query separator map with the redirects. Caddy 2.8.4 silently discards the newer prefixed query placeholder. Test a URL with and without a query string before activating new rules.

The local preview serves the same redirects with local destinations. Static hosts can serve the generated HTML fallback files. The sitemap lists the independent module references under `/modules/` and excludes shortcut URLs. Existing manual fragments remain valid.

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
- The combined site uses the root of [docs.signal-cult.works](https://docs.signal-cult.works/) and one directory per product ID. Existing Pages URLs from [products.json](../shared/kit/docs/products.json) are mapped to these root paths in the combined web output. The site includes its GitHub Pages CNAME file. The landing generator omits its historical link/ redirect in combined mode. Offline Audio navigation stays relative.

## Local verification

Run python tools/test_pages.py for quick negative tests. The full check starts a separate loopback server and uses Playwright. Set SC_PAGES_JOBS=1 on memory-constrained machines. The default runs up to four independent checks.

The crawl retrieves every payload file, verifies its MIME type and SHA-256, follows local navigation and tests the project 404, mobile menus, query strings, chapter and marker links. The shared manual checks and product tests cover both formats at 390 and 1440 px, with additional layout widths. The legacy routes below are simulated by the preview server. GitHub Pages does not provide these redirects automatically.

| Old site path | Combined path at docs.signal-cult.works |
| --- | --- |
| /signal-cult-audio-vcv/drift/#lab | audio/drift/#lab |
| /signal-cult-audio-vcv/filtercult/#lab | audio/filtercult/#lab |
| /signal-cult-audio-vcv/plate/ | audio/#plate |
| /signal-cult-video-vcv/#FormatMaster/12 | video/#FormatMaster/12 |
| /signal-cult-link-vcv/?from=rack#start-de | link/?from=rack#start-de |
| /signal-cult-vst3-vcv/#drums | patchport/#drums |

Link normalizes #start-de to #start after selecting German. Check external release downloads and historical files online after publication.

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

## Publish the verified snapshot

Maintain all Rack code, manuals, website sources and releases in [rewired/signal-cult-rack](https://github.com/rewired/signal-cult-rack). Keep the Resolve/OpenFX repository separate. Use the [public site](https://docs.signal-cult.works/) and its audio/, video/, link/ and patchport/ paths. The former [GitHub Pages URL](https://rewired.github.io/signal-cult-rack/) redirects to the custom domain. Preserve chapter fragments, query strings, language selection and offline navigation.

Generate and verify the combined site locally with tools/pages.py as described in [the Pages guide](PAGES.md). On explicit publication, append only the verified static site to the existing published-site branch of signal-cult-rack. Keep .nojekyll and the CNAME for docs.signal-cult.works, and check the deployed files. Preserve the active tour branch and any uncommitted website work. Never publish development release links before their assets exist.

Keep signal-cult-vcv, signal-cult-audio-vcv, signal-cult-video-vcv, signal-cult-link-vcv and signal-cult-vst3-vcv archived with Pages, history, release tags and downloads intact. Verify old URLs after publication. Use patchport-vX.Y.Z tags with --latest=false and [stable Patchport downloads](https://docs.signal-cult.works/patchport/download/). Keep the combined plugin as the latest release.

1. Confirm the full source SHA on GitHub and check a clean clone with recursive submodules and Git LFS. Run the full build, check and dry run above. Review the manifest delta, including any removed files. Retain historical downloads and media. Check the release tags and asset names for both products.
2. In a separate checkout of the latest published-site tip, apply only the reviewed site/ files. Preserve the previous tree and commit history. Compare the staged blobs with the manifest, including .nojekyll and CNAME. Keep the site below the Pages size limit. Never push a source checkout, a private build directory, offline HTML or a rehearsal repository to this branch.
3. Push a normal fast-forward commit. GitHub Pages serves the root of published-site from this repository. Do not start the former delivery workflow. Check the Pages deployment, SHA-256 of live content, the tour, the four manuals, Patchport downloads and redirects at both widths. Check all release asset links. Roll back with a new commit restoring the previous verified tree.
4. Keep the historical delivery tools for the original migration only. The five archived repositories forward their index documents directly to the new site. Preserve their original non-index files. The legacySiteUrl entries support preview tests. The original LAN16 UUID namespace is permanent.
