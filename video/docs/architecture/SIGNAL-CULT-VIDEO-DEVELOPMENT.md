# Signal Cult Video — Development Guidelines

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/) · Engineering standard · Revision 2

**Goal.** Live playback, take replay and automated tests should evaluate the same video graph independently of Rack panel lifetimes. Keep the existing OpenGL renderer as the reference. Graph decoupling is valuable even if no shaders are ever fused.

Apply these rules only to the behavior and interfaces a change touches. Existing modules can migrate incrementally behind adapters. A new effect can ship independently of the graph migration. CUDA, Metal, compute shaders and a general GPU abstraction are outside Revision 2.

**MUST** marks a requirement. **SHOULD** marks a recommendation. Briefly explain deviations from applicable recommendations in the change description. **MAY** marks an option.

## 1. Separate connections, frame inputs and render state

| State | Contents | When it changes |
|---|---|---|
| Graph snapshot | Module identities, directed port connections, bypass routes and other structural choices | A structural edit or a loaded take |
| Frame snapshot | Effective controls, CV, timed events, external inputs and project time | Each evaluation instant |
| Render state | Images, feedback history, simulation state and temporary resources | As the playback session advances |

**A. Separate routing.** New or migrated graph connections MUST identify both endpoints by stable module ID and port ID, with explicit input and output roles. New routing code MUST confine `PortWidget*` access to the capture adapter. Reuse the take's `wires` records. Map snapshot-local node indices to stable identities when capturing or loading the graph. Resolve live and recorded connections through the same lookup. Stored connections MUST remain usable after the panels disappear.

A take combines a graph snapshot with a timed sequence of inputs for frame evaluation. Use one logical model across capture, replay and tests. Retain the existing sample-level lane and parameter changes and reconstruct the frame snapshot at the requested sample. Preserve intervening events. Avoid a second serialization format or one sample per video frame.

Publish a coherent graph revision. On reconnect, bypass or deletion, pending evaluations MUST finish safely against their original state or be invalidated before accessing stale objects. Diagnose same-frame cycles. Model feedback as a read from previous state.

**GLB integration.** Before implementing the general GLB importer, review [GLB displays and optical video feedback](../GLB-RENDERING.md). Plan for an independent one-frame delay by default on each display input so the scene can feed back through a direct cable or a chain of effects without a separate Feedback module.

**B. Separate evaluation.** New modules MUST keep render state outside the panel. New evaluation logic MUST work without constructing a panel. Migrate by family, starting with Channels, Tone, Blend+ and Color Source. Leave Media, Sharing and Islands until later. A widget-free OpenGL test still needs a graphics context. Routing tests can run without one.

**Acceptance.** Each migrated family MUST have a live versus take replay comparison test. Decoupling is complete when take export runs without calling `createModuleWidget` and all 20 example patches have matching live and replay frames for identical captured inputs. Document and justify any tolerance for comparisons across execution environments. Track unsupported outputs as open cases.

Keep structural migration separate from algorithm, timing and precision changes. With identical inputs, initial state, GPU, driver and format, a routing-only refactor MUST preserve output pixels exactly. Compare captured frames before and after the change, including take replay.

## 2. Keep time and history reproducible

- The audio callback MUST remain lock-free and allocation-free. It MUST NOT wait for rendering, compilation, I/O or resource transfers.
- Live and recorded evaluation MUST use the same project-time rules. Map integer frame indices to audio samples using the rational frame rate and a defined rounding rule. Preserve short triggers and resets between frames. Report missing recorded inputs or event overflow rather than silently using live values.
- Each simulation or history buffer MUST advance once per logical step. A repaint, second monitor or recorder request for the same step MUST NOT advance it again. Keep independent playback sessions isolated.
- Stateful operations MUST define initialization, reset and the effects of relevant discontinuities such as pause, seek, bypass, dropped frames, resize and rate changes. Keep previous state available until all readers have finished or their GPU accesses are ordered.

## 3. Keep module work small

Use a known input and observable result to explain the behavior being changed. A test or a short implementation note is sufficient. For example, an erosion effect can specify its neighborhood, border handling and expected result on a small mask.

- Start typed operation descriptions with selected pointwise effects. They SHOULD use named parameters and identify relevant sampling, precision, alpha and clipping rules. Keep an unfused reference path and compare reference, candidate and difference images.
- Keep signal meaning separate from storage. Preserve negative distances, mask ranges and vector attributes. Keep geometry independent of rasterization where practical.
- Before adding a substantial algorithm, check existing facilities and suitable upstream implementations. For imported material, record its source, revision and license alongside existing notices. Distribution MUST satisfy all applicable licensing obligations, including required attribution, change notices and source availability.

## 4. Measure before experimenting with shader fusion

Fusion is optional. Profiling gates only the fusion experiment. Both migration steps and ordinary feature work may proceed in parallel with it. Theia and libplacebo are design references. Do not introduce libplacebo as a dependency.

The initial desktop reference is an NVIDIA GeForce RTX 2070 at 1920 × 1080 and 24 project frames per second. Keep integrated GPU results separate and identify the specific device before testing. Do not extrapolate between devices.

1. **Profile the baseline.** Use existing GPU timestamps across the 20 example patches, identifying omissions. Count only adjacent, compatible pointwise passes. Sum their exclusive GPU time without double-counting upstream work. Report the share per patch and the median across patches. Separate preview, 1080p live playback and 4K export. Record hardware, driver, rate, workload and duration.
2. **Decide whether to prototype.** The suggested starting threshold is a median eligible share of 20% of GPU frame time on the target workload. Below it, defer fusion. Choose the workload, target device and success threshold before running the experiment. Include an integrated GPU when available and flag missing coverage.
3. **Keep the experiment reversible.** A prototype MAY combine compatible pointwise operations at identical coordinates. Keep ordinary CV updates separate from program compilation. Fall back to an intermediate texture or the original passes when sampling, precision, resource limits or compilation prevent a safe merge.
4. **Decide whether to continue.** Compare warm median GPU frame time and the 95th percentile on the same workloads. Report cold compilation, peak memory, audio underruns and export throughput separately. A suggested minimum is a 10% reduction in median GPU frame time with no material regression in stability or image quality. If the agreed target is missed, retain the unfused path and stop the experiment. Pass count alone cannot establish a speedup.

**Precision test.** Send a floating-point pixel (1.25, 1, 1, 1) through RGBA Split into HSV Join, wiring all four channels in order. The normalized 16-bit intermediate clamps hue to 1, yielding opaque red. Skipping that conversion wraps hue to 0.25 and produces approximately (0.5, 1, 0, 1). Preserve the conversion or decline fusion.

## Review checklist

Use only the applicable checks. Record results, unverified configurations and reasons for any applicable SHOULD deviations.

- [ ] Routing survives reconnect, disconnect, bypass and deletion. Live and replay resolve the same connections.
- [ ] Structural changes preserve reference pixels. Relevant effects have a known input and expected output.
- [ ] Short triggers, reset and repeated requests behave correctly. Reversing consumer order leaves history unchanged. Audio never waits on the renderer.
- [ ] Imported material has the required notices. Optimization claims include comparable measurements and a tested fallback.

## Design references

| Reference | What to study |
|---|---|
| [Theia 2.2.0 graph and expression builder](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/src/Core.cpp) and [output passes](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/src/Output.cpp) | Output-driven shader assembly, scoped reuse, changing uniforms and synchronized history swaps |
| [Blender dependency graph](https://developer.blender.org/docs/features/core/depsgraph/) and [compositor domains](https://docs.blender.org/manual/en/4.5/compositing/compositor_system.html) | Evaluated state, selective updates, image placement and sampling boundaries |
| [Blender render tests](https://developer.blender.org/docs/handbook/testing/render/) | Reference images, differences and device-specific verification |
| [libplacebo shader composition](https://github.com/haasn/libplacebo/blob/aff86849a76b8cc58e11ed3694d0132398a4efbe/src/shaders.c#L711), [materialization fallback](https://github.com/haasn/libplacebo/blob/aff86849a76b8cc58e11ed3694d0132398a4efbe/src/renderer.c#L2068) and [dispatch](https://github.com/haasn/libplacebo/blob/aff86849a76b8cc58e11ed3694d0132398a4efbe/src/dispatch.c#L758) | Internal merge checks, fallback to a texture, pass signatures and changed-value uploads. |
