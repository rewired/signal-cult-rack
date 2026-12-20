# Scene model

A snapshot references immutable geometry, object rows, attribute columns, hierarchy and optional
source metadata. Keep geometry, topology, transform, appearance and schema revisions separate.
A modifier publishes changed columns while sharing all unaffected storage. Readers retain their
snapshot until evaluation completes. Never mutate the input of a sibling branch.

* Geometry holds points, open paths or closed contours with line, quadratic and cubic segments.
  Preserve winding and fill rule, including holes. Primitive parameters may survive until path editing.
* A row references geometry by handle. It stores a stable identity, parent, local transform and style.
  A group can own children without geometry. Reject cyclic parents. Traverse siblings in source order.
* Derive instance identity from persistent source key, parent identity and replica key. Detect collisions
  when building the table. Sorting changes index only. Seed random values from ID and saved seed.
* Instances share geometry until a contour edit materializes a private copy. Bound expansion before
  allocating. Keep text, grapheme spans, shaping clusters, word and line references separate from glyph IDs.
  One cluster can own several glyphs and a ligature can span several graphemes.

Test branch isolation, reorder stability, holes, nested transforms, duplicate keys and empty input.
