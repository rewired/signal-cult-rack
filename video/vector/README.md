# Signal Cult Vector Core

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/) · [Architecture](../docs/architecture/vector/README.md)

Include `<scv/vector.hpp>` from the local include directory. This C++17 library has no Rack or
graphics dependency. Construct scenes on a worker or render thread. Building snapshots allocates memory.

```cpp
auto grid = scv::grid(scv::circle(.08), 8, 8, {.25, .25}, 101, 42);
auto index = grid.find("index");
auto wave = grid.transform([&](size_t i) {
    scv::Transform t;
    t.position.y = .1 * std::sin(6.283185307 * index->at(i));
    return t;
});
auto matrices = wave.world();
```

Retain the source scene while reading borrowed columns. Object and instance columns currently
use one value per row. Scene columns broadcast. Parents must precede children. The transform
callback supplies a local delta. Selection weights each delta once. Cache tokens distinguish
siblings within one process. Persist source IDs and seeds for reproducible random values.

Run `make -C vector test` from the Video repository for C++17 and C++20. Timings cover scene
construction, a random rotation and world matrices in one pass. They exclude rendering.
The optional integration test requires a kit containing attribute controls. During development
use `make -C vector test-mapping SC_KIT_DIR=../../signal-cult-vcv/kit` with sibling checkouts.

This library covers 2D affine transforms, contour storage and instancing. The [Rack adapter](../src/vector_modules.hpp)
owns VEC ports, CV sampling and rasterization. See the [integration test](../docs/architecture/vector/MODULES.md)
for build and verification instructions. Font shaping is pending.
