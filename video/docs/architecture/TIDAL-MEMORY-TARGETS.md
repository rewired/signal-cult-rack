# Tidal Memory render targets at 3840 × 2160

The revised graph saves **110.954 MiB** of render-target payload per instance in this example. The comparison uses the full RGBA paths of `2ffe1d8` and the optimized paths in the same isolated Rack host. GPU: GeForce RTX 2070, OpenGL 4.6, driver 610.88. No 3D workloads were used.

| Maximum sampled payload | Baseline MiB | Revised MiB | Reduction |
| --- | ---: | ---: | ---: |
| Live graph, both monitors | 950.829 | 839.875 | 11.7% |
| Take replay including the export packing buffer | 998.290 | 887.336 | 11.1% |

The replay baseline agrees with the [earlier UHD measurement](UHD-CACHE-PROFILE.md). The reported values are the maximum of the per-frame target counters. Physical driver residency, transient allocations between samples, host memory, encoder buffers and driver overhead are outside this metric. Scratch targets can be shared across nodes, so savings depend on the rest of the graph.

## Storage changes

| Allocation | Baseline | Revised | Saved bytes |
| --- | --- | --- | ---: |
| Full-resolution Fast Blur | Three RGBA16F targets | One RGBA16F output and one R16F working target | 116,121,600 |
| Reaction Diffusion state | Two 222 × 125 RGBA16F targets | Two 222 × 125 RG16F targets | 222,000 |
| Total | | | 116,343,600 |

- Fast Blur resolves all inputs before borrowing scratch. At full resolution it works backwards from the resolve pass to select alternating targets. The final pass always reads from scratch and writes the private RGBA output. At reduced resolution it retains distinct working targets as needed. Unused second scratch ownership is released.
- Islands marks only opaque grayscale outputs. A blur of such an input preserves identical RGB components and unit alpha. R16F scratch stores the red channel at the same precision and expands it to (R, R, R, 1) through texture swizzling. Color, UV, centroid and unknown sources retain RGBA storage. Public output textures keep their original formats, including for direct readback. An unavailable compact format or missing swizzle support leaves the RGBA path available.
- Reaction Diffusion samples only A and B in its two internal state buffers. RG16F preserves both half-float values. RGBA remains the fallback. Public outputs and the simulation step order are unchanged.
- The Time Field atlas retains its full 16 slots at 1920 × 1080 (253.125 MiB), including feedback and freeze semantics. No history is truncated. The optional cache budget is unchanged.

## Verification

- Live storage runs cover 36 frames each at 24 project fps. The allocation counter stays constant after the first frame in both runs. A third run builds a separate reference evaluator graph against the same live modules, controls and time. Both monitor textures match component for component on all 36 frames (72 images). The combined storage of both graphs in this comparison run is excluded from the live figures.
- Two independent panel-free exports of the same take alternate execution order on each of 16 frames. Every normalized RGBA16 image matched before packing. The profiler attributes changes in target bytes to the active graph. Each export also allocates a 960 × 6480 RGBA16 packing texture at construction (47.461 MiB). The sum of both graph counters and both packing targets matches the shared counter throughout.
- The permanent test exercises Reaction Diffusion, Islands and Fast Blur on 24 frames each of gradient and color data, with three working resolutions, one to eight passes and a changing simulation grid. It compares the full and optimized paths and verifies live versus panel-free replay. A separate storage assertion bounds full-resolution scratch usage. Additional mask and field modulation chains passed.
