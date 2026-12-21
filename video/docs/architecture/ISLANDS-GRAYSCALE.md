# Islands grayscale outputs at UHD

The baseline is f7c9885. This change keeps the normalized 16-bit value of ID, Random, Area, Gradient and Edge in a single R16 channel. Texture sampling returns (R, R, R, 1). The shader, label table, tracking and analysis resolution are unchanged. Color, Center and UV retain RGBA16.

## When compact storage is safe

Fast Blur opts in for image and mask, Time Field for its map and Relief for its shader inputs. Live and replay check every destination of the same output in the current graph before the first draw. Each evaluator must explicitly support sampling that port in its current state. Unknown destinations, bypassed consumers and inputs that might forward the source or copy raw pixels keep the shared map in RGBA16 for all readers. A raw consumer on a different outlet has no effect. Direct rendering without a sampling request, missing texture swizzle support and failed R16 framebuffer allocation also select RGBA16.

The allocator reserves a new texture name before deleting the previous texture. This keeps OpenGL from recycling the same name while a saved texture attribute state can still restore the previous channel mapping. The old storage is released before allocating the new storage.

The cache holds one frame per outlet and time. A diagnostic inspecting an already rendered compact frame must sample it or read red and reconstruct the other components. Raw GL readback and framebuffer blits ignore swizzles. A new consumer may opt in only if it never forwards the texture or uses those operations on that input.

## Tidal Memory at 3840 × 2160

Each compact map saves 49,766,400 bytes (47.461 MiB), reducing storage from eight to two bytes per pixel. Tidal Memory uses three eligible maps. The peak figures below count render targets, excluding driver overhead, CPU buffers and encoder memory.

| Path | RGBA16 baseline | Compact maps | Saved |
| --- | ---: | ---: | ---: |
| Live | 839.875 MiB | 697.493 MiB | 142.383 MiB (16.95%) |
| Take replay including packing | 887.336 MiB | 744.953 MiB | 142.383 MiB (16.05%) |

The two live runs measure separate graphs. The paired replay shares one Fast Blur R16F scratch target. For a standalone comparison the table charges that 15.820 MiB target to both graphs and includes one 47.461 MiB packing target per export. The paired counter counts the shared target once.

## Pixel checks

The isolated Rack host used an NVIDIA GeForce RTX 2070 with driver 610.88. The comparison switch disabled only compact Islands storage. No 3D modules were loaded.

- Pattern → Islands → Fast Blur ran for two UHD frames per scalar outlet per variant. Each nonempty map was read before blur and compared against the full live reference in normalized unsigned 16-bit values, including replicated green and blue and opaque alpha. The filtered results also matched across variants and between live and panel-free replay.
- Both Tidal Memory live monitors matched the reference graph at the same time and control values for 36 frames each. Two panel-free exports of the same take matched on all 16 frames before packing. These comparisons use normalized RGBA16 readback.
- The regular performance fixture exercises all eight maps with Reaction Diffusion and Fast Blur at three scales over 24 frames per map and variant. Storage checks cover direct requests, shader consumption, bypass, a second cable and the texture swizzle.

## Shared outputs after 5be32ba

An eligible map keeps one R16 target across all its consumers. At UHD this saves 47.461 MiB per shared map compared with the previous multi-consumer RGBA16 path. The saving is per outlet, independent of the number of cables. Tidal Memory already used three eligible maps before this extension, so its target totals stay unchanged.

The UHD test connects one Islands output to both Fast Blur inputs and Relief height, then combines the two branches with Blend. It reverses the Blend inputs to exercise both traversal orders. A mixed case additionally feeds the same Gradient map to the unregistered Blend mask input, requiring RGBA16.

- All five scalar maps in both orders and the two mixed cases passed at 3840 × 2160. Each case used two frames, an RGBA16 reference and the candidate, with live capture and panel-free replay for each variant.
- The instrumentation checked the actual map format, one map draw per frame, nonempty pixels and all normalized 16-bit components against the live reference. The merged output was compared as RGBA floats across variants and between live and replay.
- The storage test also toggles bypass on a second Fast Blur before it renders. The shared target switches to RGBA16 and back to R16 on subsequent frames. A non-sampling consumer then forces RGBA16 again.
