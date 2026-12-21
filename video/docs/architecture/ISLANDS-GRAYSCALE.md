# Islands and Channel Split grayscale outputs at UHD

The baseline is f7c9885. This change keeps the normalized 16-bit value of ID, Random, Area, Gradient and Edge in a single R16 channel. Texture sampling returns (R, R, R, 1). The shader, label table, tracking and analysis resolution are unchanged. Color, Center and UV retain RGBA16.

## When compact storage is safe

Fast Blur opts in for image and mask, Time Field for its map and Relief for its shader inputs. Key, Grade, Transform and Channel Split accept the active video input. Channel Join accepts all four component inputs. Curves and Color Ramp use the effective mix to decide whether to sample or forward. Blend and Blend+ also accept compact inputs under the conditions below. Live and replay check every destination of the same output in the current graph before the first draw. Each evaluator must explicitly support sampling that port in its current state. Unknown destinations, bypassed consumers and inputs that might forward compact storage or copy raw pixels keep the shared map in RGBA16 for all readers. A raw consumer on a different outlet has no effect. Direct rendering without a sampling request, missing texture swizzle support and failed R16 framebuffer allocation also select RGBA16.

The allocator reserves a new texture name before deleting the previous texture. This keeps OpenGL from recycling the same name while a saved texture attribute state can still restore the previous channel mapping. The old storage is released before allocating the new storage.

The cache holds one frame per outlet and time. A diagnostic inspecting an already rendered compact frame must sample it or read red and reconstruct the other components. Raw GL readback and framebuffer blits ignore swizzles. A new consumer must keep compact storage away from those operations and from downstream readers without a sampling contract.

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

The original UHD test for 62e532f connected one Islands output to both Fast Blur inputs and Relief height, then combines the two branches with Blend. It reversed the Blend inputs to exercise both traversal orders. At that revision the mixed case used the Blend mask as an RGBA16 reader. The current regression test routes the mask through Blend+ Chain, which can pass through the original texture.

- All five scalar maps in both orders and the two mixed cases passed at 3840 × 2160. Each case used two frames, an RGBA16 reference and the candidate, with live capture and panel-free replay for each variant.
- The instrumentation checked the actual map format, one map draw per frame, nonempty pixels and all normalized 16-bit components against the live reference. The merged output was compared as RGBA floats across variants and between live and replay.
- The storage test also toggles bypass on a second Fast Blur before it renders. The shared target switches to RGBA16 and back to R16 on subsequent frames. A non-sampling consumer then forces RGBA16 again.

## Blend, Blend+ and Key after 62e532f

| Input | Compact storage |
| --- | --- |
| Key image, Blend mask, Blend+ layer masks | Eligible when active |
| Blend A and B | Both image inputs must be wired and OpenGL 3.0 available |
| Blend+ layer image | No cable on the corresponding layer send or direct output |
| Blend+ layer insert return | No cable on the corresponding direct output |
| Blend+ chain and bus returns | Keep RGBA16 because unity gain can forward the source |

An unwired Blend peer leaves the remaining image on the ordinary path. If a wired peer unexpectedly produces no image, Blend expands the compact map into its own RGBA16 target with an unfiltered texel fetch. This exceptional path costs one extra pass and an RGBA16 target. It preserves all 16 bits and opaque alpha for subsequent raw readers. A Blend+ direct or send request at the root of a take uses the ordinary layer read even when no outgoing cable is recorded.

The isolated UHD comparison on the RTX 2070 disabled only compact Islands storage in the reference. Each configuration used two frames of live capture and a panel-free take replay for each variant. The test read the original map as unsigned 16-bit components, checked its storage format and draw count, and compared the final RGBA float pixels.

- Ten configurations placed each of the five maps on A or B, also feeding the Blend mask, Key, a Blend+ layer, its mask and an insert return. The mixer used both groups. Swap changed between frames. Each map occupied 15.820 MiB instead of 63.281 MiB, saving 47.461 MiB per shared map.
- Two mixed configurations added a Blend+ chain connection and kept the shared map in RGBA16. Two more used a connected but empty Key on either side of Blend and checked the expansion path.
- Three configurations requested Key before a layer send, direct output or direct output with an insert return. The same map stayed RGBA16. Intermediate tap pixels were also compared between live and replay.

All 17 configurations matched. The unchanged Tidal Memory regression still matched on 72 live monitor images and 16 replay frames. Its existing map consumers already qualified for compact storage.

## Grade, Curves and Color Ramp after 21264b0

Grade samples the active image. Curves and Color Ramp accept compact images when the effective mix, including CV, is nonzero and the module is active. Color Ramp also accepts the selected stop color and each individual stop color. The stop lookup still samples the center pixel. Palette mode skips the stop lookup.

Bypass or zero mix requests the original image with ordinary storage. If another consumer already cached R16 in the same frame and a control subsequently changes to passthrough, the shared expansion shader restores RGBA16 before forwarding. This exceptional path uses one pass and the consumer's output target. Curves and Color Ramp require OpenGL 3.0 for that fallback in addition to the usual swizzle and red texture capabilities.

### Verification

The isolated Rack host compared RGBA16 Islands storage with the candidate on the RTX 2070 at 3840 × 2160. Each configuration ran for two frames per variant, both live and in a panel-free take replay. The comparison checked the map format and draw count, each normalized 16-bit component, and the final output as RGBA floats. All 14 configurations matched.

- Each of the five grayscale maps drove Grade → Curves → Color Ramp, then drove the three modules in parallel with Blend combining their results. The active tests switched from ramp to palette and from luminance to blue.
- Two Gradient cases used the selected and fixed stop inputs separately with a different video source. The other two Gradient cases set Curves or Color Ramp to zero mix in a shared graph. Only the zero-mix cases required RGBA16.
- The storage regression at 96 × 48 covered bypass, resume and a change to zero mix after the first reader had cached the map. Raw readback confirmed equal RGB and full alpha. The ordinary regression also compared the OpenGL reference with typed image operations.
- The shared R16 map saves 47.461 MiB per eligible UHD outlet, irrespective of the number of readers. Tidal Memory uses Grade on a color output and its target totals were unchanged. Integrated GPUs and other drivers were not tested.

## Transform and Channels after c101b62

Transform samples R16 with the original normalized precision and texture filtering. Its own output stays RGBA16 so pixels outside the source can be transparent. Channel Join reads the luminance of each connected input, including the fourth input that supplies alpha. Missing input defaults are unchanged.

Each Channel Split output is an opaque grayscale image, including the output representing source alpha. The split component remains normalized and clipped to 16 bits before Join reads it. Split checks the graph separately for each outlet. A raw consumer on one outlet forces RGBA16 there while other eligible outlets retain R16. The reference path, direct rendering, unsupported hardware and failed compact allocation use RGBA16. A diagnostic reading an already cached R16 outlet must account for its swizzle.

### UHD verification

The isolated Rack host on the RTX 2070 compared forced RGBA16 storage against compact storage at 3840 × 2160. Each configuration used two frames per variant in both live capture and panel-free replay. The first pair of spaces was RGBA and Lab, the second HSV and HSL.

- ID, Random, Area, Gradient and Edge each drove a serial Transform → Split → Join chain and a shared graph. The shared graph sent a transformed image, two split components and the original map to Join. Rotation, zoom, translation and both mirror axes changed the sampled region.
- Gradient also covered a direct connection to all four Join inputs and a mixed graph with the second Split output routed through Blend+ Chain. All four graphs ran in all four spaces for Gradient.
- All 16 configurations matched. The test checked actual target formats, the normalized values of the original map and 352 Split draws across all runs, and the final RGBA floats. Independent tests covered bypass, connecting and removing a raw consumer, partial Join inputs, clipping, channel defaults, repeated reads and the OpenGL reference path.
- Four eligible UHD Split targets use 63.281 MiB instead of 253.125 MiB. The saving is 189.844 MiB for Split alone and 237.305 MiB with one additional compact Islands map. These are texture payloads calculated from verified dimensions and formats. Tidal Memory already used compact maps and its measured totals stayed unchanged. Other drivers and integrated GPUs were not tested.

## Remaining 2D inputs

The baseline is 6614b76. The sampling contract covers the remaining eligible image, mask and modulation field inputs. The graph checks each outlet independently. A detached evaluator must accept the port and support sampling in its current state. Live sinks declare their own capabilities. Recorder captures the graph and sample lanes, so its live connection does not force raw storage. The replay export root still requests a full image.

- Feedback samples its image, mask and return. Its history stays in the original format. Grid Rot requires RGBA16 when it blits images into history. It can sample compact input with history disabled.
- Warp without a required map, inactive CRT SIM and Broken FM at zero mix can pass through their source. These paths keep RGBA16. A late transition to raw access after another reader cached a compact frame requires expansion before forwarding or copying.
- Monitor preview, Video to Signal scans and Splice's outgoing resize sample the source. Video Send shares a texture with external software and keeps RGBA16. Sources without raster inputs and 3D are outside this change.

### UHD verification

The isolated Windows Rack host on the RTX 2070 used a changing Pattern → Channel Split source. The same red component drove all image, mask and field inputs on one consumer at a time. Two frames per configuration ran live and in detached take replay with forced RGBA16 and with automatic selection. The checks compared the actual 16-bit Split values, the selected storage, one Split draw per frame and the complete 3840 × 2160 RGBA float output before encoding.

All 28 consumer configurations matched. The permanent fixture lists the modules in `grayReaders`. Four additional configurations verified RGBA16 fallback for Warp, CRT SIM, Broken FM and Grid Rot. Together these accounted for 256 Split draws. Coverage is per configuration and does not exhaust every mode or output.

A separate live fan-out connected Monitor, Recorder, Video to Signal and Splice to a single UHD outlet. The preview, scan line, raster and local 1280 × 720 bridge target matched the full-storage reference at their respective output sizes. This test kept Recorder connected but idle. It did not open an external Theia or texture-sharing session.

Tidal Memory matched for 36 live frames with two monitors and 16 replay frames. The three compact maps still save 142.383 MiB against forced RGBA16. The compact totals remain 697.493 MiB live and 744.953 MiB for standalone replay including packing. Other drivers and integrated GPUs were not tested.
