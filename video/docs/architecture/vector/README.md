# Vector system

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-vcv/)

Design baseline for the first prototype. SignalCultVideo owns the modules and distribution. The
vector/ library builds and tests as C++17 without Rack, NanoVG, OpenGL or a font backend.
The Rack adapter evaluates shared mappings and rasterizes the first three primitives.

| Contract | Decision |
| --- | --- |
| [Scene model](SCENE-MODEL.md) | Share immutable geometry and preserve identity across branches. |
| [Attributes](ATTRIBUTES.md) | Resolve stable source keys before processing. |
| [Coordinates](COORDINATES.md) | Use picture height for both axes. |
| [Evaluation](EVALUATION.md) | Sample live and offline graphs on the project timeline. |
| [Rendering](RENDERING.md) | Rasterize only at explicit boundaries. |
| [Modules](MODULES.md) | Prove the pipeline with 64 circles, then substitute glyphs. |

The shared kit owns the optional CV/ATTR editing layer, mapping schema and controls. Video owns
scene semantics, VEC ports, GPU resources, capture integration and font discovery. Keep the current
shared gitlink until the tested kit changes are available upstream. No new plugin ID or patch migration.
