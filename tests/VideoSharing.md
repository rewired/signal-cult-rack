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

## macOS build and test

Native macOS builds target the selected Rack architecture (x86_64 or arm64). Install Xcode with the Metal toolchain, jq, zstd and the matching Rack SDK. From the project root with RACK_DIR exported, run these steps.

```sh
make clean
make dep
make -j3
make dist
make test-syphon
```

The dependency step downloads a checksum-pinned [Syphon source archive](https://github.com/Syphon/Syphon-Framework/tree/f4761677a45b8034a3c2069ec0f3d2553da81fba), builds and signs the framework. The plugin resolves it via its own loader-relative rpath. The package includes the framework binary, resources, signature and license. Use a clean build with SYPHON=0 on every make invocation to omit it. Non-Darwin cross builds omit it by default.

Run test-syphon in a logged-in graphics session. It checks discovery, asymmetric RGBA pixels, a width change, separate sender and receiver flips and reconnection by name. The test uses an independent executable with the same adapter. The CI target test-native reports a skip when no usable pixel format or IOSurface import exists. A skip leaves pixel transfer unverified.

Install the extracted package in a clean Rack profile. Connect Pattern to Video Send, select its unique name in Video Receive and connect OUT to Monitor. Check a second Syphon application in each direction, including transparency and vertical orientation. Change resolution, bypass, restore, remove the sender and recreate it. Check that the selected name survives patch reload. Try a build without Syphon and verify that the name and flip setting survive. With Theia use a Syphon-enabled sender build.

## Linux feasibility and implementation plan

The [sharing guard](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/src/Output.cpp#L8-L15) enables only Spout and Syphon. On Linux SHARE resets to off and reports "Sharing is not in this build". The [GLFW window](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/src/Output.cpp#L694) shares a context with Rack inside the process. It does not expose a stream to other applications.

For equivalent behavior, retain the saved settings and report unavailable sharing. Window capture is a separate manual option to test. Native Linux send and receive would require a separate backend and a compatible peer. No Linux transport can be inferred from Theia's SHARE control.

### Recommended order

1. **Start with a working PipeWire link.** Implement the existing Sender and Receiver interfaces in a Linux-only translation unit. Keep the PipeWire runtime optional so loading an unrelated module never requires a daemon. Use one thread loop, registry and core per plugin instance group. Publish a Video/Source output stream with a unique node.name and readable node.description. Discover permitted video sources, resolve the saved name to the current object.serial and set PW_KEY_TARGET_OBJECT on an input stream with autoconnect. Never persist the numeric node ID. On ambiguity require a selection. On removal or daemon restart clear stale IDs and reconnect. Desktop capture on Wayland is a separate portal use case.
2. **Prove the CPU path first.** Negotiate packed BGRA with alpha and BGRx with opaque alpha. On little-endian Linux these correspond to DRM ARGB8888 and XRGB8888. Validate stride, crop, offset and size before reading shared memory. Convert the panel's RGBA16F to 8-bit at the boundary. Reuse PixelRead in src/gpu_transfer.hpp for fenced readback and upload the newest complete frame to the receiver target. Avoid the synchronous fallback in LiveRead on the UI thread. At 1920 Ã— 1080 and 60 fps one 4-byte stream moves about 498 MB/s per full copy.
3. **Probe the actual Rack context.** In SharingPanel::step check the current GLFW context creation API, EGL display and GL extensions. A working system EGL library alone proves nothing about Rack's current context. Start with EGL contexts supporting EGL_EXT_image_dma_buf_import and GL_OES_EGL_image with the required entry points. Query formats and modifiers where supported. Reject external-only textures for the 2D FBO path. On GLX, missing entry points, incompatible GPUs or failed FBO tests use shared memory. Do not switch Rack's context backend.
4. **Receive via DMA-BUF.** Offer a modifier-bearing EnumFormat first and a separate shared-memory format without modifiers. Parse the negotiated modifier property, including linear value zero. Inspect actual spa_data types. Import only image planes with their fd, offset, pitch and modifier as an EGLImage. Keep sync metadata separate. Cache imports per buffer generation. Blit or draw into the existing normalized 2D target, applying flip once. This still involves GPU work but removes CPU pixel copies.
5. **Send via DMA-BUF.** Test GBM allocations on the same render device for the peer's modifier intersection. Fixate a working format and modifier, advertise matching plane counts and allocate the pool through the producer buffer callbacks. Import each renderable buffer into a private FBO. Draw the borrowed source before publish returns. Never expose a Rack texture ID as an fd. Renegotiate shared memory if allocation, import or synchronization fails.

### Ownership and acceptance

Keep all Rack GL calls on the UI thread and all stream lifecycle operations on the PipeWire loop. Pass bounded frame slots between them. Drop late frames instead of accumulating latency. A received buffer remains leased until the final GPU read completes. A sent buffer becomes available only after GPU writes complete. Start with nonblocking GL fence polling on the UI thread and verified implicit synchronization. Negotiate explicit sync only with working acquire and release timeline support. On resize invalidate the generation, retire outstanding fences and release imports before recycling buffers. Never close borrowed descriptors or use stale callbacks after teardown.

Test with two independent processes. Use pw-dump to inspect nodes and pw-link to confirm routes. Log the actual memory type, DRM format, modifier, plane count, dropped frames and GL readbacks. Compare asymmetric pixels including alpha, odd widths, flips, resize, source replacement, daemon restart and context destruction. Exercise GLX and EGL, forced shared memory and rejected modifiers. Require zero CPU pixel readbacks on the DMA-BUF path. Keep Linux sharing disabled until the fallback works on a real Rack desktop.

References include [PipeWire streams](https://docs.pipewire.org/page_streams.html), [DMA-BUF negotiation and synchronization](https://docs.pipewire.org/devel/page_dma_buf.html), [EGL import](https://registry.khronos.org/EGL/extensions/EXT/EGL_EXT_image_dma_buf_import.txt) and [modifier queries](https://registry.khronos.org/EGL/extensions/EXT/EGL_EXT_image_dma_buf_import_modifiers.txt).
