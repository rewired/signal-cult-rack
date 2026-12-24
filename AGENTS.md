# Signal Cult development

Use `SignalCult` for the combined plugin. An early Video beta used the same ID. Keep old installations in separate profiles and never infer compatibility from that ID alone. Preserve personal files and settings. Do not add aliases or automatic converters.

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

Keep Audio, Video, Link, Patchport, shared code and documentation together in this repository. Read shared/kit/guidelines before editing. Include dependent changes in the same branch. External Ableton Link and Asio remain pinned.

Build SignalCult at the root. Preserve the root version, registered IDs and model order during structural changes. Run python assemble.py manifest after module edits and python assemble.py check before builds. Keep Patchport independent under patchport/ with its own version and worker. Never include it in the Library build.

Author documentation in English first. Build and verify manuals locally with tools/local_manuals.py --check. Keep manual generation and deployment out of GitHub Actions. Retain the existing public URLs and offline navigation. Publish only on release or explicit request.

Use context-specific Stoermelder GLUE labels in patches, generators, demos, tutorials and connected visual manual overviews. Label the actual role or configured result, such as `Circle` for a Shape set to Circle, `Kick decay` for the kick envelope, or `Cyan fill` for its Vector Render. Avoid labels that simply repeat the printed module name. Preserve the actual module name in reference documentation and control descriptions. On Signal Cult panels, place and size the GLUE label so the native module title and signet remain fully visible. Check the rendered bounds on narrow panels and in both themes.

## Combined release workflow

Follow [the release guide](tools/RELEASE.md) for every combined release. Use `python tools/release.py prepare VERSION` for the reviewed main commit, `status` for progress and `resume` after interruptions. Verify all four Rack jobs, package checks, license checks and local QA on the exact candidate SHA. Only Link desktop may reuse a complete successful four-platform build from a main ancestor with identical build inputs and verified artifact digests. Record both commits and recheck provenance before publishing. Use `python tools/release_ci.py` for CI alone. Automatically retry only confirmed GitHub-hosted runner allocation failures, up to three retries.

Use `publish VERSION` only for an authorized release. Verify public downloads before updating Pages, then verify the installed Windows package and backup. Run `library VERSION` only for a requested Library submission. Keep Patchport separate. For a timed dry run of pushed main use `python tools/release.py rehearse --head` with local publication simulation and a disposable installation profile. Use `rehearse VERSION` to compare a published tag with its downloads. Leave tags, releases, branches, Pages, the active Rack profile and the Library untouched during either rehearsal.

## Required panel design review

For every new or revised button, pad, selector, toggle, display or interactive area, follow [the Shared Kit control catalogue](shared/kit/guidelines/PANEL-CONTROLS.md). Reuse an existing component. If no component fits, define and implement the reusable control in the kit before its first module consumer. Never invent or copy a local control style. Verify optical alignment, states and hit areas in Light and Dark at 100%. Run `python assemble.py check`. Do not bypass the existing widget inventory.

## Website and archives

Maintain all Rack code, manuals, website sources and releases in [rewired/signal-cult-rack](https://github.com/rewired/signal-cult-rack). Keep the Resolve/OpenFX repository separate. Use the [public site](https://docs.signal-cult.works/) and its audio/, video/, link/ and patchport/ paths. Keep the former [GitHub Pages URL](https://rewired.github.io/signal-cult-rack/) working as a redirect. Preserve chapter fragments, query strings, language selection and offline navigation.

Generate and verify the combined site locally with tools/pages.py as described in [the Pages guide](tools/PAGES.md). On explicit publication, append only the verified static site to the existing published-site branch of signal-cult-rack. Keep .nojekyll and the CNAME for docs.signal-cult.works, and check the deployed files. Preserve the active tour branch and any uncommitted website work. Never publish development release links before their assets exist.

Keep signal-cult-vcv, signal-cult-audio-vcv, signal-cult-video-vcv, signal-cult-link-vcv and signal-cult-vst3-vcv archived with Pages, history, release tags and downloads intact. Verify old URLs after publication. Use patchport-vX.Y.Z tags with --latest=false and [stable Patchport downloads](https://docs.signal-cult.works/patchport/download/). Keep the combined plugin as the latest release.

## Signal Cult Video

Before planning, implementing or reviewing any change that affects Signal Cult Video, you **MUST** read and follow the [Signal Cult Video Development Guidelines](video/docs/architecture/SIGNAL-CULT-VIDEO-DEVELOPMENT.md) alongside the shared guidelines. This requirement also applies to changes in shared code, integrations and tooling that affect Video, wherever they are made.

Use the guidelines’ review checklist before completing the change. Record the applicable verification results, any unverified configurations and the reasons for any deviations from **SHOULD** recommendations.
