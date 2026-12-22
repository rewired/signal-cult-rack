# Signal Cult Video sharing tests

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/)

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

## Linux PipeWire

Use a running PipeWire session with a session manager such as WirePlumber. This implementation connects local video nodes, including other instances of Signal Cult Video. It does not request desktop capture. Theia 2.2.0 cannot act as a Linux peer.

The [sharing guard](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/src/Output.cpp#L8-L15) enables only Spout and Syphon. On Linux SHARE resets to off and reports "Sharing is not in this build". The [GLFW window](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/src/Output.cpp#L694) shares a context with Rack inside the process. It does not expose a stream to other applications.

### Build and load

Install pkg-config and the development headers for libpipewire-0.3, SPA, EGL and GBM. On Ubuntu install libpipewire-0.3-dev, libegl-dev and libgbm-dev alongside the Rack build tools. Use the normal make dep, make and make dist targets. If the development packages are missing, make dep extracts checksum-pinned Ubuntu headers under dep/pipewire. No Ubuntu binaries are linked or shipped. The Library Linux sysroot supports the GBM and shared-memory paths. The optional software DMA-BUF allocator needs newer kernel headers. For builds without the backend run make clean and pass PIPEWIRE=0 on each make invocation.

The plugin opens libpipewire-0.3.so.0 at runtime. EGL and GBM are optional. Start Rack with SC_PIPEWIRE_SHM=1 to force shared memory. The UI shows No PipeWire for a missing runtime, Offline for a missing daemon and Waiting before negotiation. Use unique source names. The receiver resolves the saved node.name to a live registry entry on reconnect. An empty selection uses the first available source.

### Transport

Both sides offer packed BGRA with alpha, up to 4096 pixels per side. The preferred format uses one plane with an explicit linear modifier. The sender tests a renderable DMA-BUF on the current EGL device before advertising it. It uses GBM on a render node or the kernel udmabuf allocator when available. The receiver imports compatible buffers as EGL images. The adapter blits between these textures and the panel's 2D textures. GL fences hold the PipeWire buffer until completion. This path has no application pixel readback.

GLX, missing extensions, incompatible peers and failed DMA imports select shared memory. Video Send uses a two-slot PixelRead queue and Video Receive uploads the mapped shared memory after checking stride, offset and size. At 1920 × 1080 and 60 fps one 4-byte stream moves about 498 MB/s per full copy. The GL work stays on Rack's UI thread. Each endpoint pumps its own nonblocking PipeWire loop. No PipeWire or GL work runs in Module::process.

### Reproduce the transport tests

Use the packages in .github/workflows/pipewire.yml on a Linux host with Mesa, Xvfb, GLFW, GLEW, PipeWire and WirePlumber. From the repository root run

```sh
mkdir -p build
g++ -DSC_PIPEWIRE_TEST -std=c++17 -O2 $(pkg-config --cflags libpipewire-0.3) src/sharing_pipewire.cpp tests/pipewire_smoke.cpp -lglfw -lGLEW -lGL -ldl -o build/pipewire-test
xvfb-run -a dbus-run-session -- bash tests/run_pipewire.sh
```

The test launches a private daemon and two processes. Check forced SHM, a receiver restricted to SHM with an EGL sender, then automatic negotiation. CI sets SC_REQUIRE_DMABUF=1 to require the last transfer to use DMA-BUF. Check the per-frame byte comparisons for alpha and asymmetric colors, the change from 128 × 96 to 257 × 96 and separate vertical flips. Finally stop the sender, wait for the registry entry to disappear and start a replacement with the same name. Mesa llvmpipe tests software rendering. Repeat on physical GPUs with a matching render node to cover hardware GBM allocation.

For a Rack check, patch Pattern to Video Send and select its name in Video Receive. Patch OUT to Monitor. Check dimensions and orientation, bypass the sender, resume and reload the patch. Use pw-link -l to inspect the route. Test an external peer offering BGRA and compare the active transport. Other pixel formats, multi-plane layouts and explicit sync timelines are outside the current negotiation.

References include [PipeWire streams](https://docs.pipewire.org/page_streams.html), [DMA-BUF negotiation and synchronization](https://docs.pipewire.org/devel/page_dma_buf.html), [EGL import](https://registry.khronos.org/EGL/extensions/EXT/EGL_EXT_image_dma_buf_import.txt) and [modifier queries](https://registry.khronos.org/EGL/extensions/EXT/EGL_EXT_image_dma_buf_import_modifiers.txt).
