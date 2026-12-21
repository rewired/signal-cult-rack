# Attributes

A provider publishes an ordered schema of unique, persistent IDs and display labels. Source IDs
survive missing inputs and localization. Resolve IDs on schema or mapping changes. Never cache a
column number across a schema revision. Supply immutable numeric data to processing.

Start with scene, object and instance domains. Broadcast scene constants. Require explicit reduction
or interpolation before crossing incompatible domains. Reserve group, path and point for later.
Keep IDs integral. Expose normalized scalar components of vectors and colors separately.

| ID | Normalization |
| --- | --- |
| index | i / (count − 1), with 0.5 for a singleton |
| random | Stable unit sample derived from object identity and seed |
| selection | Weight in [0,1], default 1 |
| text.word, text.line | Normalized logical group index, shared by its glyphs |

Use the [shared mapping contract](https://github.com/rewired/signal-cult-rack/blob/main/shared/kit/guidelines/PLUGIN-ARCHITECTURE.md).
The first two modes are Add and Modulate CV. With base b, signed CV offset c, signed amount a
and unit input u, Add contributes a × u or a × (u − 0.5) in bipolar mode. Modulate contributes
c × a × u or c × a × (2u − 1). Clamp the final sum to [0,1]. Missing input contributes zero.
Apply selection once by blending the unchanged and transformed object. Read attributes from
the input snapshot to avoid dependence on parameter evaluation order.
