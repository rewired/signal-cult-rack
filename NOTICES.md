# Signal Cult Video for VCV Rack

## Scope

Copyright © 2026 rewired-vfx and contributors. The project LICENSE applies to the original Signal Cult code, shaders, presets, graphics, documentation and example patches. It combines BSD 3-Clause with Commons Clause 1.0, including the restriction on selling the software. Keep both parts together. The same text is included in licenses/Signal-Cult.txt for existing source references.

Third-party material retains its own terms. The preview films are provided for demonstration. No separate reuse rights to the films are granted.

## Spout for Windows

Video Send and Video Receive use [Spout 2.007.018](https://github.com/leadedge/Spout2/releases/tag/2.007.018) by Lynn Jarvis. See [the Spout license](licenses/Spout.txt). The x64 MT DLL comes from `Spout-SDK-binaries_2-007-018.zip` (SHA-256 `6b6101ad860b7c42128d715a6d8f2dfdfcc1df2a64dde7c04317c11d059d27ea`). The header in `vendor/spout` reserves the MSVC overload slot for GetName and omits the static factory declaration for dynamic loading with MinGW. Only use the C-compatible method signatures across this compiler boundary.

## Music

“Blacker Vespers”, “Druckkammer” and “The Architecture of Silence” were composed and recorded by Signal Cult. Music and sound recordings © 2026 Signal Cult. All rights reserved.

The software license excludes these compositions and their recordings, including the music encoded in the Rack sequences and the audio embedded in the tutorial videos. You may play the tutorials and run the example patches. The license for the technical patch setup grants no rights to reuse or distribute the music separately.

## Source inventory

The reference for shared effects is [SIGNAL CULT](https://github.com/rewired/signal-cult), local source revision `f3822869a633b9fd549767f668c13506121d0197`. Paths in the middle column refer to that tree. Rack implementations adapt controls, processing or presentation to the Rack video graph. The revision identifies the comparison tree, not necessarily the first port.

| Effect | Reference | Rack sources |
| --- | --- | --- |
| Broken FM | plugins/broken-fm | src/broken_fm*.hpp, src/gpu.hpp and res/broken-fm |
| CRT SIM | plugins/crt-sim | src/crt_controls.hpp, src/crt_sim.hpp and res/crt-sim |
| Raster Rupture | plugins/raster-rupture | src/raster_rupture.hpp and res/raster-rupture |
| Grid Rot | plugins/grid-rot/native/generated/parameters.hpp | src/grid_parameters.hpp matches this file including the five ZASH presets. See also src/grid_areas.hpp, src/grid_rot.hpp and res/grid-rot. |
| Bucket Rot | plugins/bucket-rot | src/bucket_rot.hpp |

The shape and noise implementations are in src/distance.glsl.hpp, src/shape_noise.hpp and src/gpu.hpp. Design references include modular video workflows, Blender texture controls and Houdini distance-field operations. A design reference does not establish code authorship. The source inventory does not certify the independent origin of every formula.

## Runtime and assets

- [VCV Rack 2.6.6](https://github.com/VCVRack/Rack/blob/v2.6.6/LICENSE.md) supplies the host and SDK. This plugin uses the non-commercial plugin exception and is distributed free of charge. The project is independent of VCV.
- [Rack Component Library](https://github.com/VCVRack/Rack/tree/v2.6.6/res/ComponentLibrary) graphics © 2016–2023 [VCV](https://vcvrack.com/), [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/). The host supplies the jack artwork. Signal Cult adds colored rings. Manual illustrations include screenshots, cropping and numbered overlays. Core module designs, where visible, are © 2016–2023 VCV under [CC BY-NC-ND 4.0](https://creativecommons.org/licenses/by-nc-nd/4.0/).
- Oxanium SemiBold © 2019 [The Oxanium Project Authors](https://github.com/sevmeyer/oxanium), SIL Open Font License 1.1. See licenses/Oxanium-OFL.txt. Other Rack fonts are loaded from the host.
- [NanoSVG](https://github.com/memononen/nanosvg), © 2013–2014 Mikko Mononen. src/media_decode.cpp compiles the rasterizer from the Rack SDK. See licenses/NanoSVG.txt for the header notice.
- Windows Media Foundation, WIC, OpenGL and the Windows runtime are system dependencies. [FFmpeg and FFprobe](https://ffmpeg.org/legal.html) are external executables. The installed build determines the available codecs and applicable terms. NVENC requires a compatible NVIDIA driver. No FFmpeg executables, GPU drivers or Rack SDK are bundled.
- Example patches reference Rack Core, VCV Fundamental, Signal Cult Audio Drift, Valley and Vult Modules Free. They contain wiring and parameters. Install the referenced plugins separately. The manual provides module links. The music tutorials use the Druckkammer and Blacker Vespers arrangements with stereo from their respective patches.
