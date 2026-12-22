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
| selection | Weight in [0,1], default 1 (driven by Vector Select) |
| layer | Normalized input slot from Vector Merge, 0.5 for a single active layer |
| text.character, text.word, text.line | Normalized logical index of the first visible cluster in this row |
| text.inWord, text.inLine | Logical cluster index within its original word or line |
| text.wordLength | Cluster count divided by the longest visible word length |
| text.advance, text.width, text.height | Relative advance and bounds divided by the corresponding visible maximum |
| text.baseline | Baseline in image coordinates, clamped from top (0) to bottom (1) |
| text.randomWord, text.randomLine | Stable unit sample shared by members of a word or line |

Use the [shared mapping contract](https://github.com/rewired/signal-cult-rack/blob/main/shared/kit/guidelines/PLUGIN-ARCHITECTURE.md).
The first two modes are Add and Modulate CV. With base b, signed CV offset c, signed amount a
and unit input u, Add contributes a × u or a × (u − 0.5) in bipolar mode. Modulate contributes
c × a × u or c × a × (2u − 1). Clamp the final sum to [0,1]. Missing input contributes zero.
Apply selection once by blending the unchanged and transformed object. Read attributes from
the input snapshot to avoid dependence on parameter evaluation order.
