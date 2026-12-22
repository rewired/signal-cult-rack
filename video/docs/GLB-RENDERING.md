# GLB displays and optical video feedback

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/) · [Video development guidelines](architecture/SIGNAL-CULT-VIDEO-DEVELOPMENT.md)

> **Implementation status:** `Mesh` now implements multi-material binary glTF 2.0 import (PBR metallic-roughness, normal/emissive/AO maps, `KHR_texture_transform`, `KHR_materials_unlit`, UV0/UV1, alpha mask/blend, multi-scene selection, Node-TRS, skeletal skinning, and morph targets), automatic `SC_DISPLAY_*` emissive screen selection, **1-frame optical video feedback** (`Video delay (1 frame · feedback)` + `Clear feedback history`), four `VIDEO` input modes (`Base color`, `Emissive / Screen`, `Reflection / MatCap`, `Vertex displacement`), 3D render passes (`Beauty`, `Depth`, `Normals`, `Part / Material ID`), `Solid`/`Wireframe`/`Points` styles, and the optional `Mesh CV` expander (`MeshCV`). Multi-frame delay rings (`0–32` frames) and multiple simultaneous `SC_DISPLAY_02+` inputs remain future work described below.

**Original design notes for the GLB importer.** Give each display input an independent delay of one project frame by default. Implement delayed inputs in the Video engine so other modules can reuse them. The existing Feedback module remains optional.

## First prototype

Load a virtual CRT television with a visible bezel. Connect its video output to a monitor and back to its own display input. Frame the set so the bezel appears inside the screen on the next frame. Roll the set slightly around the viewing axis. Each successive image should appear smaller and rotated further. The geometry and camera projection produce the recursion.

```text
GLB video out ──┬──► Monitor
                └──► CRT Sim ──► Broken FM ──► GLB display in (1 frame)
```

Start with a direct cable, then insert the effects shown above. The screen should show the processed return while the outer cabinet stays sharp. Each trip through the loop applies the effects again.

## Asset and input contract

The [current Mesh loader](../src/mesh.hpp) accepts the private layout of the bundled Sigil. Extend import support to multiple materials and UV coordinates. Preserve the existing Sigil rendering.

- In Blender, assign a separate material named `SC_DISPLAY_01` to the screen and map its UVs to the full image. Use `SC_DISPLAY_02` and subsequent numbers for independent inputs. Surfaces sharing a name show the same feed. Keep the cabinet and glass separate.
- Sample the incoming video texture as emissive screen content. A black or disconnected screen must still leave the rest of the scene visible. Invalidate the scene cache when the displayed frame changes, even with stationary geometry.
- Proposed controls per input include Delay (0–32 whole project frames), Brightness, Reset, Freeze and Fit (Contain, Cover or Stretch). Use the shared Base and Influence controls for Delay and Brightness. Validate the upper delay limit against GPU memory before committing to the range.

## Frame evaluation

The [current renderer](../src/plugin.cpp) rejects same-frame cable cycles. Feedback SEND already demonstrates reading previous state. A ring buffer alone cannot break a cycle if the renderer still requests the return before finishing the scene.

For project frame `n`, use the same graph snapshot, timed controls and evaluation rules in live playback and take replay. Resolve routes by stable module and port IDs. Keep history in the playback session, independent of panel lifetime.

1. For delay `d ≥ 1`, read the stored input from `n − d` or opaque black if unavailable. Queue the current input for later capture. For delay zero, evaluate the source immediately. Diagnose any cycle consisting entirely of same-frame dependencies.
2. Render and cache the scene output for frame `n`. All consumers can now read it, including effects on the return path.
3. Evaluate queued returns against that cache, including any further delayed inputs discovered along the way. Stage each input once. Keep all previous images readable until GPU reads are ordered.
4. Commit staged images together for future frames. A second monitor, recorder or repaint at the same project time must never advance history twice.

## History and memory

Use an on-demand GPU ring per active delayed input. Retain immutable images or copy them on the GPU before upstream targets are reused. At 1920 × 1080, 32 RGBA8 images occupy about 253 MiB per display before staging and scene targets. Check the total budget across displays and report allocation failures. Keep loading, allocation and GPU work off the audio thread.

Proposed behavior for the prototype:

- Start empty. Reset clears history before reading, even during Freeze. Preserve short reset pulses between frames. Freeze holds the displayed image and suspends capture until released. Pause stops advancement.
- Clear affected history on disconnect, reconnect, bypass transitions, resize or frame-rate changes. Invalidate pending work on graph edits or deletion. A longer delay reads black for any missing history.
- Advance intervening logical frames when presentation skips frames. For a seek, rebuild from a known initial state using recorded inputs. Report missing inputs.

## Acceptance tests for implementation

| Test | Expected result |
| --- | --- |
| Feed a numbered image sequence at delays 0, 1 and 4 | At frame 10 the screens show 10, 9 and 6. UV orientation is correct. |
| Run the CRT prototype, then set the direct loop to zero delay | The default produces nested images. Zero delay produces a cycle diagnostic without hanging. |
| Cross-connect two scenes with delays 1 and 4 | A single flash returns after five project frames. Reversing monitor order gives identical frames. |
| Reset between frames, freeze, reconnect, bypass and delete | No stale images or invalid accesses. The first frame after reset shows a black screen inside the visible cabinet. |
| Compare live and panel-free take replay on the same GPU, driver and format | Identical captured inputs and initial state produce identical frames. Repeated reads leave history unchanged. |
