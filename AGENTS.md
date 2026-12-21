# Signal Cult development

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-vcv/)

Keep Audio, Video, Link, Patchport, shared code and documentation together in this repository. Read shared/kit/guidelines before editing. Include dependent changes in the same branch. External Ableton Link and Asio remain pinned.

Build SignalCultRack at the root. Preserve the root version, registered IDs and model order during structural changes. Run python assemble.py manifest after module edits and python assemble.py check before builds. Keep Patchport independent under patchport/ with its own version and worker. Never include it in the Library build.

Author documentation in English first. Build and verify manuals locally with tools/local_manuals.py --check. Keep manual generation and deployment out of GitHub Actions. Retain the existing public URLs and offline navigation. Publish only on release or explicit request.
