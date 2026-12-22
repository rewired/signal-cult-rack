# Signal Cult Patchport release workflow

## Product and distribution

Patchport is a permanent standalone Signal Cult plugin. Maintain its own directory, version, tests and Windows x64 package. Publish releases only through GitHub for now. Keep it separate from the Signal Cult Audio bundle and VCV Library submissions.

- Keep the Rack slug `Patchport` and module IDs `PluginHost`, `CVSidecar`, `AudioOut` and `TriggerNotes` stable. Existing patches and presets need no ID migration.
- Keep the matching `plugin.dll` and `vst-worker.exe` together in `Patchport-<version>-win-x64.vcvplugin`. Keep VST3 build dependencies local to this project.

## Release workflow

1. Build from patchport/ in [rewired/signal-cult-rack](https://github.com/rewired/signal-cult-rack) and use patchport-vX.Y.Z tags. Keep GitHub visibility and release publication separate decisions.
2. Keep the manifest brand and author set to `Signal Cult` and the name set to `Patchport`. Verify the Rack browser entry and reopen existing patches.
3. Prepare English documentation with a visible [Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/) link, Windows requirements and installation instructions. Verify the standalone package, worker recovery and state recall before publishing.
4. Publish with `--latest=false` and verify the combined release remains latest. Update the versioned release URL in shared/kit/docs/products.json and the manual and README download links. Verify [Patchport downloads](https://rewired.github.io/signal-cult-rack/patchport/download/) and all assets. After publication, link the GitHub release from the shared Signal Cult landing page as a separate optional download.

## Local installation

The user wants each newly built and verified Patchport version installed immediately in their regular Windows VCV Rack. The installation belongs to the release task and is already requested. Apply the filesystem approval rules for writes outside the workspace.

- Use the user's regular plugin directory at `%LOCALAPPDATA%\Rack2\plugins-win-x64`.
- With Rack closed, install the package and verify the installed version and file hashes against the build.
- With Rack running, leave the session open and put the verified `.vcvplugin` in the plugin directory for Rack to install on its next launch. Verify the queued package hash and report that the update takes effect on restart.
