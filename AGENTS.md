# Signal Cult development

Use `SignalCult` for the combined plugin. An early Video beta used the same ID. Keep old installations in separate profiles and never infer compatibility from that ID alone. Preserve personal files and settings. Do not add aliases or automatic converters.

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-vcv/)

Keep Audio, Video, Link, Patchport, shared code and documentation together in this repository. Read shared/kit/guidelines before editing. Include dependent changes in the same branch. External Ableton Link and Asio remain pinned.

Build SignalCult at the root. Preserve the root version, registered IDs and model order during structural changes. Run python assemble.py manifest after module edits and python assemble.py check before builds. Keep Patchport independent under patchport/ with its own version and worker. Never include it in the Library build.

Author documentation in English first. Build and verify manuals locally with tools/local_manuals.py --check. Keep manual generation and deployment out of GitHub Actions. Retain the existing public URLs and offline navigation. Publish only on release or explicit request.

## Signal Cult Video

Before planning, implementing or reviewing any change that affects Signal Cult Video, you **MUST** read and follow the [Signal Cult Video Development Guidelines](video/docs/architecture/SIGNAL-CULT-VIDEO-DEVELOPMENT.md) alongside the shared guidelines. This requirement also applies to changes in shared code, integrations and tooling that affect Video, wherever they are made.

Use the guidelines’ review checklist before completing the change. Record the applicable verification results, any unverified configurations and the reasons for any deviations from **SHOULD** recommendations.
