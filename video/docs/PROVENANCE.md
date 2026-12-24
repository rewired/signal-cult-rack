# Signal Cult Video source review

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Component notices](../NOTICES.md)

## Visual guide media

The Pattern, palette, 3D operation and camera studies in `visual/` are standalone renders of the in-tree GLSL, with no external footage. Run `python video/docs/render_guides.py` from the repository root with ModernGL, Pillow, FFmpeg and an OpenGL driver that supports GLSL 1.20. Normal manual builds use the stored media. The script reads control defaults from the Rack metadata in `volume/`, samples the beauty pass at 480 × 270 and records one 72-frame cycle per path at 24 fps. Labyrinth retains the existing performance excerpt. The Shape CV cards use schematic outlines at the default aspect, side count and detail.

Distance Field and SDF Boolean share the `combineField` implementation in `src/distance.glsl.hpp`. Both chapters use the same eight reference images. The signature effect comparison uses the common input and five named outputs from `captures/factory.tsv`.

## Source notices

The rights holder confirmed the additional GPL-3.0-or-later grant for the Rack ports,
artwork, shaders and presets on 20 December 2026. The five intense Grid Rot presets
were commissioned within the original project. Their former prefix was an internal
creative direction. Only display strings changed. The preset sequence, values and
serialization are unchanged.

At 5c300d0, 85 source and fragment shader files were screened against 98 selected
files from [the original project](https://github.com/rewired/signal-cult/tree/f3822869a633b9fd549767f668c13506121d0197).
The longest exact token overlaps included Grid Rot parameters and the CRT SIM,
Raster Rupture and Grid Rot renderers. The upstream OFX SDK, nlohmann/json,
MP4Box.js and Companion toolchain are outside the Rack port dependencies.

Two Blender v4.3.0 references, [noise.cc](https://github.com/blender/blender/blob/v4.3.0/source/blender/blenlib/intern/noise.cc)
and [material noise](https://github.com/blender/blender/blob/v4.3.0/source/blender/gpu/shaders/material/gpu_shader_material_noise.glsl),
produced no exact 22-token runs. Identifier-normalized runs at 44 tokens
matched unrelated media code. The comparison is limited to these files.
The SDF review covered the local segment, triangle, circular arc, heart, polygon
and Boolean constructions. Standard mathematical patterns recur across shader
libraries. The original source of every formula could not be established.

The SpoutGL fork replaces the old Gist-derived channel shuffle with its existing
ANGLE conversion, replaces the specialized memory copy and supplies a local
nearest-neighbour sampler. Run tests/spout_copy.cpp with SpoutCopy.cpp on Windows.
The notices identify the remaining PBO, logging and extension references.
The rights status of any code beyond the cited upstream licenses has not been
independently certified.

## Heart distance field

The heart uses a square rotated by 45 degrees with a semicircle on each upper
edge. Its tip and notch are 1/1.1 canvas units from the centre. Reflection
reduces evaluation to the right half. In the square frame, the half side is
1/(1.1 √2). Beyond the diameter, the closest point lies on the circular cap.
On the other side the boundary candidates are the exposed segment and the
central notch. The exposed side determines the sign there. This construction
uses the existing segment primitive and leaves shape indices and patch data
unchanged.
