# Optional GPU cache budget

Signal Cult Video shares 128 MiB (134,217,728 bytes) across the optional procedural textures of all live and replay graphs in one loaded plugin. The limit covers texture payloads. Driver overhead, temporary driver allocations and the physical residency of deleted textures are outside this accounting.

| Cache | Format | Payload |
| --- | --- | ---: |
| Noise Voronoi seed grid | 192 × 64 RGBA32F | 196,608 bytes |
| Raster Rupture paper fields | RG32F, 1920 × 1080 | 16,588,800 bytes |
| Raster Rupture paper fields | RG32F, 3840 × 2160 | 66,355,200 bytes |

Two UHD paper textures plus eight grids fit within the chosen limit. Output, scratch and temporal history buffers retain their normal allocation paths. No changes apply to 3D.

## Adding a cache

Use `OptionalCacheTarget` only for data that the shader can reproduce directly. The shared counter reserves the payload before GL allocation. Existing owners retain their reservations until invalidation, resize, release or destruction. A same-size, same-format hit requires no additional space. Failed allocation returns the reservation. On denial, compute directly and retry on the next eligible request. Never evict another graph's texture or skip history updates. The limit is a compile-time constant in `CacheReservation`.

## Regression checks

- Build and run `video/tests/cache_budget.cpp` with C++17, threading enabled and assertions active. It tests zero, overflow, the exact limit, repeated release and 64 rounds of 16 simultaneous contenders for four slots.
- Run `checkCacheBudget` in the Rack performance suite. It checks exact fit, reuse at the limit, refusal, resize, recovery and return to the original charge. A 16-frame Noise to Raster Rupture chain changes mode, seed, angle and damage. It compares float RGBA output for direct calculation, normal admission, full reservation and recovery at 64 × 32. Each run also compares the live output and Noise probe to panel-free take replay.
- Force exhaustion with a reservation for the remaining budget. This exercises the admission path without inducing physical GPU memory exhaustion.

## Local validation

The isolated Rack host on a GeForce RTX 2070 (OpenGL 4.6, driver 610.88) passed the checks above. The following comparisons use the same build with free and fully reserved budgets. Each live run rendered 60 frames. Readback covered the first 12 per monitor and all 16 UHD frames per take before encoding, using RGBA unsigned 16-bit components.

| Example | 1080p live images | UHD replay images | Cache draws live / replay, free | Cache draws live / replay, full | Mismatched images |
| --- | ---: | ---: | ---: | ---: | ---: |
| Signal Cult - Feedback | 24 | 16 | 18 / 5 | 0 / 0 | 0 |
| Rupture Lab | 12 | 16 | 1 / 1 | 0 / 0 | 0 |

The full reservation remained at 134,217,728 bytes through both runs. With free space, each replay returned to the live graph's original charge when the export ended. Each subsequent patch started at zero. These results cover one GPU and compare each resolution against its own baseline.
