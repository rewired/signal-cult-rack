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
