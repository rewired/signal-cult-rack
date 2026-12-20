# Patchport source comparison

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-vcv/) · [License notices](../NOTICE.md)

20 December 2026. All ten source files under src/ at a016438 were compared against
the [Carla archive](https://github.com/falkTX/Carla/tree/97a9e0740baf6df2df942495c02532a624c44682)
and [Cardinal archive](https://github.com/DISTRHO/Cardinal/tree/0a530b73273afc914ec71a78e9165cd28c53b599).
This pass scanned 1,371 and 338 C, C++, Objective-C and header files respectively.
The file selection and tokenization differ from the [earlier six-file review](PROVENANCE.md).

After stripping comments, the comparison looked for contiguous runs of 22 tokens,
then 44 with identifiers and strings normalized. Exact matches in four files in
each archive involved ASCII Base64 character ranges, the chromatic note-name
table, NanoVG drawing calls and Rack menu construction. These are short common
patterns. Normalization also flags repeated declarations and control flow.
It does not establish common authorship. Neither project is linked by the build.

This review found no basis for adding a Carla or Cardinal runtime dependency.
It cannot establish independent origin for every implementation, separately
fetched submodule, rewritten fragment or older revision.
