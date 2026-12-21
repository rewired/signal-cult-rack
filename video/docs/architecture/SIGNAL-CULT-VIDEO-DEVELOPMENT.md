# Signal Cult Video — Development Guidelines

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-vcv/) · Engineering standard · Revision 1

These rules govern new and revised Signal Cult Video features, including modules, render operations, live presentation, recording, offline rendering and hardware acceleration. They apply regardless of source layout, build organization or team structure.

**MUST** and **MUST NOT** define requirements. **SHOULD** requires a documented reason for deviation. **MAY** identifies an option. Examples and references are informative. A future capability described here is not a claim that it ships today.

Apply the rules to the behavior and interfaces touched by a change. Existing implementations may stay behind adapters. A structural migration MUST preserve observable behavior and MUST be reviewable separately from changes to algorithms, precision or timing.

## 1. Reuse before implementation

Before introducing a new renderer subsystem or substantial algorithm, check existing Signal Cult facilities, established libraries and relevant upstream implementations. Record the candidates considered and the deciding trade-off in the change description. Prefer the smallest maintainable solution that meets the contract.

| Choice | Use when | Required evidence |
|---|---|---|
| Reuse an existing facility | It already meets the behavior and portability requirements | Coverage of the new use case |
| Integrate a library | Its public API fits and its dependencies are acceptable | Supported targets, build and redistribution terms, failure behavior |
| Adapt isolated upstream code | A bounded implementation is useful without the surrounding framework | Provenance, dependency review, preserved notices, changes and parity tests |
| Implement locally | Existing options conflict with timing, behavior, portability, licensing or maintenance needs | Reason and a reference example or test |

For imported or translated code, shaders, tables and test assets, maintain a provenance record with upstream name, immutable revision, original location, rights holders, exact license identifier, relevant dependencies, modifications, dates and an update owner. Verify the terms of each imported component and the combined distribution. Preserve required license texts, notices, attribution and change markings. Provide corresponding source and build information where required. A project-level license alone is insufficient evidence. If rights remain unclear, keep the material out of the distribution.

## 2. Separate creative intent from execution

| Responsibility | Owns | Must work without |
|---|---|---|
| Rack integration | Ports, patch state, parameters, CV, events and topology changes | A particular optional GPU SDK |
| View | Controls, interaction, previews and diagnostics | Authority to advance simulation time |
| Operation | Typed inputs, outputs, parameters and behavior | A visible widget or native graphics context |
| Graph and scheduler | Dependencies, evaluation order, caching, pass boundaries and lifetimes | A specific shader language |
| Backend | Native resources, compilation, dispatch and synchronization | Access to live Rack widgets |
| Presentation and I/O | Display, media, sharing, readback and encoding | Authority to change creative state |

New operation descriptions MUST be constructible and testable without creating a panel. A host adapter may capture Rack connections and values. It MUST publish stable identities and coherent snapshots. Persistent plans MUST NOT retain unguarded widget or module pointers. Deleting, bypassing or reconnecting a module MUST invalidate affected references safely, including pending work.

Keep the dependency direction explicit. Audio and transport code MUST remain usable without video backends. Shared infrastructure SHOULD contain only concepts with a demonstrated cross-product use.

## 3. Define an operation before choosing a shader

A visible module can expand into several operations. Several operations can execute in one pass. Each new operation MUST specify the following in its definition or adjacent tests.

| Contract | Required details |
|---|---|
| Inputs and outputs | Types, units, optional inputs, defaults, errors, bypass and output relationships |
| Parameters | Names, ranges, defaults, modulation, update rate and whether a change affects program structure |
| Spatial behavior | Working resolution, domain, orientation, pixel centers, aspect, interpolation and boundary handling |
| Numerical behavior | Precision, valid ranges, clipping, rounding, singularities and acceptable error |
| Dependencies | Input versions, time, events, history, external resources, seeds and discontinuities |
| Execution | Sampling footprint, side effects, resource access and legal optimization boundaries |
| Verification | A known input, expected result and comparison method |

Use named, typed parameters. Backend-specific positional slots belong inside adapters. Keep mathematical functions independent of resource bindings wherever practical. Shader source, generated code and device-specific kernels MUST implement the same observable contract.

## 4. Plan work from the requested outputs

1. Capture the topology and identify requested outputs, including previews, recorders, monitors, sharing and signal conversion.
2. Walk reachable dependencies. Reject same-frame cycles with a useful diagnostic. Represent feedback through explicit previous-state edges.
3. Lower modules into operations. Share equivalent computations only when inputs, sampling coordinates, domain, time and history agree.
4. Group compatible operations. Materialize an intermediate image when semantics, reuse or measured cost require it.
5. Bind frame values, execute the plan, publish completed outputs and advance each state exactly once per logical step.

Separate three invalidation decisions. **Topology** determines which operations are reachable. **Program structure** determines which executable is valid. **Content** determines whether a result can be reused. A knob movement, CV value or time update MUST NOT trigger compilation unless it changes a declared structural specialization. A cable change MAY require a new plan while reusing compiled programs.

Cache keys MUST cover all relevant dependencies. Include backend and device compatibility, source revision, bindings, formats and specialization where they affect compiled code. Include input versions, effective parameter values, domain, time and history where they affect results. Treat unversioned external input as volatile. Bound caches and invalidate native objects on context or device loss.

When profiling expensive branches, vary one parameter at a time and record which operations rerun. A cache hint MAY influence retention or eviction. It MUST NOT override dependency tracking. Verify that cached and uncached results agree when an upstream input changes.

## 5. Generate shaders for compatible sections

Follow the useful part of Theia's output-driven approach. Build expressions for reachable operations, reuse repeated expressions within a compatible scope and bind changing data separately. Preserve typed operations until backend selection. Raw GLSL strings MUST NOT become the common graph representation.

| Example | Default planning decision |
|---|---|
| Gain → contrast → invert at identical coordinates | Candidate for one pointwise program |
| Multiple consumers of one expensive procedural field | Compare shared materialization with repeated evaluation |
| Consecutive affine transforms | Compose only if sampling, clipping and intermediate precision allow it |
| Blur, displacement or coordinate remapping | Account for neighborhood reads and repeated evaluation of upstream expressions |
| Feedback, simulation or temporal accumulation | Make previous-state reads and next-state writes explicit |
| Monitor, recorder, external sharing or video-to-signal | Preserve each consumer's observable result, timing and format |

Fusion MUST preserve intermediate clamps, alpha semantics, quantization, branch behavior and required sampling. Equivalent expressions sampled at different coordinates are distinct. A shader that expands a costly generator at every blur tap can be slower than an intermediate texture.

Set limits for generated code size, binding counts and compilation cost. On unsupported combinations or compilation failure, fall back to a validated split plan or report the affected operations. Never silently display stale content as a successful render. Retain a diagnostic path from generated statements to the originating operations. Compilation MUST stay off the audio thread.

**Expression reuse.** Within a sampling scope, reuse a pure upstream result by stable producer identity and output. A new coordinate evaluation needs a fresh scope or an equivalent explicit key. Assign unique names to generated temporaries. Bind runtime values from a snapshot. Keep physical module identities out of reusable program keys when the generated structure is identical.

**Dispatch and fallback.** Check output extent, binding layout, identifier collisions, device limits and compute workgroup compatibility before combining sections. If a merge fails, materialize the producer and retry the consumer with a texture input. Fall back to the original passes if necessary. Cache by generated program content and compatible pipeline state, never by the address of a temporary source string. When skipping unchanged uniform uploads, track the last values actually written to the shared program across all users. Test alternating two instances with different values.

**Precision regression fixture.** Feed a floating-point pixel (1.25, 1, 1, 1) into RGB Split and connect its four outputs in order to HSV Join. The existing normalized 16-bit intermediate clamps hue to 1, producing opaque red. Passing 1.25 directly to the hue function wraps it to 0.25 and produces approximately (0.5, 1, 0, 1). A fused path must retain the intermediate storage semantics or decline the merge. Include a second consumer of one channel to check reuse.

**History example.** A color chain feeds both a recorder and a feedback loop. The color operations may share a pass. Both consumers must see the same logical color result. All readers of the previous feedback state must finish or establish ordered GPU dependencies before that state is reused. Adding a second monitor must leave the feedback sequence unchanged.

## 6. Preserve data meaning and geometry

Separate semantic type from storage format. Color, mask, alpha, signed distance, coordinates, flow, depth, normals, simulation state, audio samples and vector scenes have different rules. Do not apply display transforms or automatic color clamping to numerical fields. Preserve signed distances and document their units.

Color operations MUST specify working space, transfer function, alpha association, HDR behavior and conversion at output boundaries. Test transparent edges and out-of-range values. A format conversion that changes results MUST be explicit.

Represent image extent and spatial transformation separately when deferring sampling. Specify when the image must be realized. Rotating a cropped image and cropping a rotated image are different operations.

Keep vector paths, text layout, attributes, transforms, instance identities and geometry independent of native graphics objects. Preserve instances until an operation requires concrete geometry. Rasterization MUST define coverage, fill rules, antialiasing and output semantics. A change to rasterization MUST NOT silently alter the source scene.

## 7. Make time and history explicit

Use an integer frame index, rational frame rate and sample position for project scheduling. Define the mapping and rounding at frame boundaries. Keep project time, presentation time, wall time and simulation time distinct. A repaint MUST NOT advance creative state.

The audio callback MUST remain allocation-free and lock-free. It MUST NOT wait for rendering, compilation, encoding, file access or resource transfers. Publish bounded snapshots for continuous controls. Preserve discrete events such as short triggers and resets with sample timing or equivalent loss-aware event tracking. Define overflow behavior and expose missed data.

Stateful operations MUST define initialization, seed, fixed or variable step policy, reset, pause, bypass, seek, dropped frames, resize and rate changes. Define which outputs read prior state and when new state becomes visible. Keep independent playback sessions isolated. Live and offline execution MUST share operation semantics. Document deliberate preview approximations and keep them out of final output unless explicitly selected.

For recorded playback, use captured inputs and project timing. Report missing required samples or media. Never silently substitute unrelated live controls. Reproducibility claims MUST state their scope, including media, seeds, device, precision and tolerances.

## 8. Manage resources and optional backends

Use opaque resource handles at backend boundaries. Track ownership, generation, device, extent, format, intended access and completion. Distinguish temporary, per-frame, persistent and externally owned resources. A handle MUST remain valid until its last consumer has completed. Scratch storage MUST NOT escape as a persistent result.

Budget memory across all in-flight frames, history, media, scratch storage and encoder queues. Reuse compatible storage only after outstanding accesses are ordered. Bound queues. Define live overload and lossless export behavior separately. Release resources on cancellation, context destruction and device loss.

OpenGL remains the compatibility and reference path during migration. The standard build and normal operation MUST remain possible without optional accelerator SDKs or drivers. Select devices by demonstrated capabilities. Store device preferences locally. Patches and takes MUST remain portable across supported devices.

Treat CUDA as a compute option and Metal as a graphics and compute option. Declare required features per operation. Keep native types inside adapters. Validate format support, device identity, ownership transitions and synchronization before sharing resources. Measure interop and transfer costs across the entire chain. Prefer contiguous work on one device when it reduces total cost. Avoid unnecessary host transfers.

If acceleration is unavailable, choose a verified compatible path. If no equivalent exists, report the limitation explicitly. Never change simulation history, precision or export settings silently during fallback.

## 9. Verify behavior before optimizing

Use the existing OpenGL path and known mathematical fixtures as references. Preserve an unfused comparison path for new fusion rules. Test the affected rows below and record the results. Mark unavailable hardware as unverified.

| Change | Minimum evidence |
|---|---|
| Graph or shader generation | Rewire, bypass, disconnect, shared output, two sampling coordinates, animated CV without recompilation, compilation failure |
| Color, field or geometry | Alpha edges, negative distances, pixel centers, aspect changes, transformed instances and appropriate analytical fixtures |
| Time or feedback | Short trigger, reset, pause, seek, dropped frame, two consumers in reversed order and a recorded replay at fractional frame rate |
| Resource handling | Resize, cancellation, context recreation, sustained memory use and bounded queues |
| Backend or optimization | Reference image, candidate image, difference image, declared tolerance, unsupported-device fallback and live audio behavior |
| External code | Reproducible upstream revision, dependency and license review, adaptation tests and distribution notices |

Use exact comparisons for discrete contracts and justified tolerances for floating-point outputs. For divergent simulations, compare short deterministic sequences and defined longer-term invariants. Never widen a tolerance solely to pass a failing test.

Performance claims MUST identify the patch or take, resolution, rate, hardware, driver, backend and test duration. Separate cold compilation from warm execution. Compare frame-time distribution, pass count, GPU time, host submission time, peak memory, transfers, dropped frames, audio underruns and export throughput as relevant. Fewer passes alone do not prove a speedup.

## 10. Review checklist

- [ ] Existing solutions were evaluated and imported material has a verified provenance record.
- [ ] Operation behavior is independent of panel lifetime and optional hardware.
- [ ] Structural changes, program recompilation and content invalidation are distinguished.
- [ ] Sampling, numerical behavior, time, history and fallback are defined.
- [ ] Resource lifetime is bounded and the audio callback cannot wait on rendering.
- [ ] Reference comparisons cover affected live and offline behavior.
- [ ] Portability, remaining limitations and any measured performance claims are documented.

## Design references

These are engineering references, not required dependencies or permission to copy unreviewed code.

| Reference | What to study |
|---|---|
| [Theia 2.2.0 graph and expression builder](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/src/Core.cpp) and [output passes](https://github.com/jayhill90/Theia/blob/be01cb93e9fb1ee4d9af91d496237fccdd40a3da/src/Output.cpp) | Output-driven shader assembly, scoped reuse, changing uniforms and synchronized history swaps |
| [Blender dependency graph](https://developer.blender.org/docs/features/core/depsgraph/) and [compositor domains](https://docs.blender.org/manual/en/4.5/compositing/compositor_system.html) | Evaluated state, selective updates, image placement and sampling boundaries |
| [Blender GPU module](https://developer.blender.org/docs/features/gpu/overview/) and [Cycles devices](https://developer.blender.org/docs/features/cycles/source_layout/) | Shader interfaces, device-specific execution and shared mathematical logic |
| [Blender render tests](https://developer.blender.org/docs/handbook/testing/render/) | Reference images, differences and device-specific verification |
| [libplacebo shader composition](https://github.com/haasn/libplacebo/blob/aff86849a76b8cc58e11ed3694d0132398a4efbe/src/shaders.c#L711), [materialization fallback](https://github.com/haasn/libplacebo/blob/aff86849a76b8cc58e11ed3694d0132398a4efbe/src/renderer.c#L2068) and [dispatch](https://github.com/haasn/libplacebo/blob/aff86849a76b8cc58e11ed3694d0132398a4efbe/src/dispatch.c#L758) | Internal merge checks, fallback to a texture, pass signatures and changed-value uploads. Use public APIs for library integration. |
| [MaterialX shader generation](https://github.com/AcademySoftwareFoundation/MaterialX/blob/main/documents/DeveloperGuide/ShaderGeneration.md) | Language-independent descriptions and target-specific code generation |
| [NVIDIA graphics interoperability](https://docs.nvidia.com/cuda/cuda-programming-guide/04-special-topics/graphics-interop.html) and [Apple mixed rendering](https://developer.apple.com/documentation/metal/mixing-metal-and-opengl-rendering-in-a-view) | Device constraints, shared images and synchronization |
