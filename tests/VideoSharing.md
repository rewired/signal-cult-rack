# Signal Cult Video sharing tests

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-vcv/)

Video Send and Video Receive keep their Rack slugs and the saved `sender` and `flip` fields. The panel owns its textures. Its per-instance sharing object is created and released on the UI thread with the OpenGL context current. The transport receives a borrowed GL_TEXTURE_2D for a single publish call. A receiver requests an appropriately sized target from the panel. Keep that target valid until the next allocation or disconnection.

## Windows

Build the plugin with the Rack SDK and run the test below from PowerShell 7 with MinGW, objdump and zstd on PATH. Pass the .vcvplugin produced by make dist.

```powershell
./tests/run_spout.ps1 -Sdk $sdk -Package $package
```

The runner extracts the package into a new Rack profile and checks the init export, DLL imports and licenses. The Rack test host loads the historical SpoutLibrary DLL as an independent test sender and receiver. Video Receive and Video Send use the SpoutGL code compiled directly into the plugin. The test compares RGBA bytes, changes dimensions, flips each end separately, stops and restarts the sender, then bypasses and restores Video Send. Check the final 7/7 and restored RGBA result. A sample taken during a size transition can still show the preceding frame.

To check against Theia, enable SHARE on a compatible Theia Output, choose Theia in Video Receive and patch it to Monitor. For the other direction, connect Media to Video Send and select Signal Cult in a Theia Source build that includes Spout input. Theia 2.2.0's SHARE sender alone does not provide this input.

## Theia 2.2.0 interoperability research

Source review only. Theia's [Output module](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/src/Output.cpp#L871-L890) publishes new frames as **Theia** under a GL state guard. The separate output window can stay closed. Test the direction Theia Output to Signal Cult Video Receive. This revision has no corresponding Spout or Syphon receiver.

### macOS

The [SDK script](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/get-syphon.sh) fetches Syphon SDK 5. The [Makefile](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/Makefile#L29-L59) enables it only for native x64 Mac builds with dep/Syphon.framework present. It packages Versions/A and rewrites the library ID to resolve via @loader_path/dep. Library builds without the framework and Apple Silicon builds skip it. The [Objective-C++ bridge](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/src/SyphonBridge.mm) creates a SyphonServer on the current CGL context and publishes the full GL_TEXTURE_2D with flipped set to NO.

Signal Cult's parked commit 274a907 adds both directions and a standalone smoke test. Reuse its ARC adapter selectively. Its unconditional Mac linkage needs an opt-in build flag and framework packaging. Gate the fallback definitions and both Windows-only status checks in src/sharing_panel.hpp on backend availability, or they will conflict with the adapter. Preserve model IDs, sender and flip.

Test a clean install without the SDK on the search path. With an asymmetric image check orientation, resize, sender restart and context teardown. Test Signal Cult Send separately with a Syphon client. Also load a saved patch in a build without the framework.

### Linux

The [sharing guard](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/src/Output.cpp#L8-L15) enables only Spout and Syphon. On Linux SHARE resets to off and reports "Sharing is not in this build". The [GLFW window](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/src/Output.cpp#L694) shares a context with Rack inside the process. It does not expose a stream to other applications.

For equivalent behavior, retain the saved settings and report unavailable sharing. Window capture is a separate manual option to test. Native Linux send and receive would require a separate backend and a compatible peer. No Linux transport can be inferred from Theia's SHARE control.
