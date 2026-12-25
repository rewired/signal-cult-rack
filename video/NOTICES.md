# Signal Cult Video for VCV Rack

## Scope

Copyright © 2026 Signal Cult and contributors. The original Signal Cult Video code, shaders, presets, graphics, documentation and technical setup of the example patches are licensed under the GNU General Public License, version 3 or any later version ([GPL-3.0-or-later](LICENSE)). The Signal Cult logo and both favicon variants are original work by Signal Cult. The four light and dark brand SVGs are also available under [GPL-3.0-or-later](LICENSE). Earlier permissions remain valid. [Music, musical sequences and recordings](#music) are excluded.

Third-party material retains its own terms. The preview films are provided for demonstration. No separate reuse rights to the films are granted.

## Mesh GLB import

Mesh uses [cgltf v1.15](https://github.com/jkuhlmann/cgltf/tree/v1.15) and [stb_image 2.30](https://github.com/nothings/stb/blob/f58f558c120e9b32c217290b80bad1a0729fbb2c/stb_image.h) for embedded PNG and JPEG images. See the [cgltf](licenses/cgltf.txt) and [stb_image](licenses/mesh_stb_image.txt) MIT notices. The local cgltf parser records whether a metallic or roughness factor was explicitly supplied. Imported models remain external to the plugin.

## Syphon for macOS

Native macOS packages include [Syphon Framework](https://github.com/Syphon/Syphon-Framework/tree/f4761677a45b8034a3c2069ec0f3d2553da81fba) by bangnoise (Tom Butterworth) and vade (Anton Marini). The framework directory under dep/syphon-arm64 or dep/syphon-x86_64 has an accompanying Syphon-License.txt.

## Spout for Windows

Video Send and Video Receive compile [SpoutGL 2.007.018](https://github.com/leadedge/Spout2/releases/tag/2.007.018) by Lynn Jarvis into the Windows plugin. See [the SpoutGL license](licenses/SpoutGL.txt) and [Spout notices](licenses/Spout.txt). The standalone SpoutLibrary DLL and its MinGW-compatible header are test fixtures only. Neither ships in the Rack package.

The Windows build includes modifications to SpoutCopy.cpp. The standard library handles memory copies. Signal Cult supplies the nearest-neighbour scaling loop. Both optimized red/blue swap paths use the SSE2 implementation adapted from The ANGLE Project Authors, [BSD terms](licenses/ANGLE.txt). The former NewbiZ Gist implementation has been removed.

SpoutGL credits [Song Ho Ahn’s OpenGL pixel buffer article](https://www.songho.ca/opengl/gl_pbo.html) for asynchronous readback, the Coin3D extension discussion for extension lookup and openFrameworks ofLog for the logging design. See [Coin3D](licenses/Coin3D.txt) and [openFrameworks](licenses/openFrameworks.txt) for their respective project terms. These are upstream references. No separate Coin3D or openFrameworks runtime is installed.

## Music

“Blacker Vespers”, “Druckkammer” and “The Architecture of Silence” were composed and recorded by Signal Cult. Music and sound recordings © 2026 Signal Cult.

The software license excludes these compositions and their recordings, including the music encoded in the Rack sequences and the audio embedded in the tutorial videos. You may download and play the examples free of charge, study them and experiment with the patches. You may share complete, unmodified official example packages free of charge with all copyright and license notices intact. The VCV Library may distribute these packages as part of the official distribution under the same conditions.

This permission does not cover separate publication or redistribution of the supplied music, sampling or commercial exploitation of the music or recordings. All other rights in these works are reserved. These terms apply only to the supplied musical content. They do not limit the GPL rights in the software and technical patch wiring or claim any rights in your own music.

## Source inventory

The signature effects originated in the author’s own Signal Cult projects for DaVinci Resolve. On 20 December 2026 the rights holder confirmed the GPL-3.0-or-later grant for the implementations, shaders, effect artwork and factory presets distributed here, including the five high-intensity Grid Rot presets. This additional grant covers the material included in this Rack project. The upstream Resolve distribution retains its own terms.

The reference for shared effects is [SIGNAL CULT](https://github.com/rewired/signal-cult), local source revision `f3822869a633b9fd549767f668c13506121d0197`. Paths in the middle column refer to that tree. Rack implementations adapt controls, processing or presentation to the Rack video graph. The revision identifies the comparison tree, not necessarily the first port.

| Effect | Reference | Rack sources |
| --- | --- | --- |
| Broken FM | plugins/broken-fm | src/broken_fm*.hpp, src/gpu.hpp and res/broken-fm |
| CRT SIM | plugins/crt-sim | src/crt_controls.hpp, src/crt_sim.hpp and res/crt-sim |
| Raster Rupture | plugins/raster-rupture | src/raster_rupture.hpp and res/raster-rupture |
| Grid Rot | plugins/grid-rot/native/generated/parameters.hpp | src/grid_parameters.hpp uses the same parameter and preset values. The last five display names are IMPACT, CHROMA KNIFE, TIME SLAP, VOID PUNCH and CASCADE. See also src/grid_areas.hpp, src/grid_rot.hpp and res/grid-rot. |
| Bucket Rot | plugins/bucket-rot | src/bucket_rot.hpp |

The shape and noise implementations are in src/distance.glsl.hpp, src/shape_noise.hpp and src/gpu.hpp. Design references include modular video workflows, Blender texture controls and Houdini distance-field operations. A design reference does not establish code authorship. The source inventory does not certify the independent origin of every formula.

## Runtime and assets

- [VCV Rack 2.6.6](https://github.com/VCVRack/Rack/blob/v2.6.6/LICENSE.md) supplies the host and SDK. The project is independent of VCV.
- [Rack Component Library](https://github.com/VCVRack/Rack/tree/v2.6.6/res/ComponentLibrary) graphics © 2016–2023 [VCV](https://vcvrack.com/), [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/). The host supplies the jack artwork. Signal Cult adds colored rings. Manual illustrations include screenshots, cropping and numbered overlays. Core module designs, where visible, are © 2016–2023 VCV under [CC BY-NC-ND 4.0](https://creativecommons.org/licenses/by-nc-nd/4.0/).
- Oxanium SemiBold © 2019 [The Oxanium Project Authors](https://github.com/sevmeyer/oxanium), SIL Open Font License 1.1. See licenses/Oxanium-OFL.txt. Other Rack fonts are loaded from the host.
- [NanoSVG](https://github.com/memononen/nanosvg), © 2013–2014 Mikko Mononen. src/media_decode.cpp compiles the rasterizer from the Rack SDK. See licenses/NanoSVG.txt for the header notice.
- Linux and macOS compile Sean Barrett’s public-domain [stb_image](https://github.com/nothings/stb) from the Rack 2.6.6 SDK for image decoding. The Windows build uses WIC.
- Windows Media Foundation, WIC, OpenGL and the Windows runtime are system dependencies. [FFmpeg and FFprobe](https://ffmpeg.org/legal.html) are external executables. The installed build determines the available codecs and applicable terms. NVENC requires a compatible NVIDIA driver. No FFmpeg executables, GPU drivers or Rack SDK are bundled.
- Example patches reference Rack Core, VCV Fundamental, Signal Cult Audio Drift, Valley, Vult Modules Free, Inklen Cable Colour Key, Stoermelder PackOne, MindMeld, Theia, Surge XT, Atomic, PUNO Vintage, Count Modula and dbRackFormulaOne. They contain wiring and parameters. Install the referenced plugins separately. The manual provides module links. The music tutorials use the Druckkammer and Blacker Vespers arrangements with stereo from their respective patches.

## Vector text and fills

- [HarfBuzz 10.4.0](https://github.com/harfbuzz/harfbuzz/tree/10.4.0) shapes text and extracts glyph outlines. See licenses/harfbuzz.txt.
- [SheenBidi 2.6](https://github.com/Tehreer/SheenBidi/tree/v2.6) resolves bidirectional runs. See licenses/SheenBidi.txt.
- [libtess2](https://github.com/memononen/libtess2/tree/8dbd6483e920311a58c9af10a10beb278efebc36) tessellates compound fills. See licenses/libtess2.txt.
- [Oxanium variable](https://github.com/google/fonts/tree/main/ofl/oxanium) ships alongside Oxanium SemiBold under the SIL Open Font License. See licenses/Oxanium-OFL.txt. Installed and project fonts remain external.
