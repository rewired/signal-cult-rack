# Islands at 3840 × 2160

Tidal Memory on a GeForce RTX 2070, driver 610.88, OpenGL 4.6 in an isolated Windows Rack host. The baseline uses the Islands shader and labeling algorithm at `4692703`. Both variants run in the same profiling build. No 3D workloads are included.

## Results

Median milliseconds per frame. The two CPU rows are host measurements inside the read and label interval. Do not add them to the GPU timestamps. The self interval includes synchronization with the CPU. Whole graph timing sums root requests before encoding.

| Interval | Live baseline | Live current | Paired replay baseline | Paired replay current |
| --- | ---: | ---: | ---: | ---: |
| Mask | 0.056 | 0.055 | 0.058 | 0.059 |
| CPU synchronous read | 0.549 | 0.624 | 0.808 | 0.812 |
| CPU labeling and tracking | 1.371 | 0.808 | 1.444 | 0.886 |
| Read and label interval | 2.436 | 1.823 | 2.687 | 2.138 |
| Table and label upload | 0.082 | 0.086 | 0.134 | 0.130 |
| Maps, four draws | 0.928 | 0.896 | 1.216 | 1.181 |
| Islands self | 3.550 | 2.868 | 4.102 | 3.539 |
| Graph | 7.496 | 6.805 | 9.044 | 8.498 |

Labeling fell by 41.0% live and 38.6% in replay. Islands self time fell by 19.2% live and 13.7% in replay. All 12 measured replay pairs favored the new labeling, map and module intervals. The map gain was small (2.9% in replay). The synchronous read took longer in the live comparison and was nearly unchanged in paired replay. Upload varied in both directions. Neither transfer path changed.

- Live uses A B B A order, 32 frames per run at 24 project fps, both monitors, 12 warm-up frames. Each column gives the median of two run medians. Live runs reload the patch independently. Their timings are sensitive to scene state, scheduling and GPU clocks.
- Paired replay uses two independent panel-free exports of the same 16-frame take. Execution order alternates per frame. Timings discard four frames. Pixel comparison includes all 16. The analysis mask is 853 × 480 at this setting, while output maps are UHD. These short runs cover one GPU and driver.
- The previous [scanline profile](ISLANDS-PROFILE.md) predates intervening optimizations. Use this same-build baseline to assess the incremental change.

## Implementation

- Retain the last compact label raster by swapping CPU buffers. Save the mapping from compact labels to persistent IDs once per previous region. Count consecutive equal labels within each accepted run and update the overlap vote once per span. This removes the frame-wide pass that expanded persistent IDs after matching. Voting still counts pixels and resolves equal overlaps by persistent ID. An empty frame retains the next ID, while reset, resize and disabled tracking restart numbering.
- Each region-wide map reads only its own table texel. Local UV returns after the bounds lookup. Only gradient needs both bounds and random direction. No additional GPU texture or frame delay is introduced. The CPU ID lookup holds at most 65,536 unsigned 16-bit entries (128 KiB payload).
- Mask threshold, readback format, upload format, connectivity and per-output cache behavior are unchanged.

## Verification

- All eight outputs were compared as normalized RGBA16, component by component without tolerance. At each of 64 × 32 and 3840 × 2160, the 12-frame fixture stored 96 baseline live images and checked baseline replay, optimized live and optimized replay against them. The recorder captured a changing Pattern input. Replay reconstructed the graph without panels and requested the additional maps in reverse order. The fixture varies threshold, minimum area, connectivity, tracking, inversion, reset, grid rows, seed and edge width. Every image matched.
- All 16 paired Tidal Memory take frames matched before encoding. The direct live comparison uses the controlled all-output fixture because independent live patch reloads can diverge.
- Standalone tests cover split and merge ties, reordered labels, empty frames, tracking switches, resize, ID wrap and overflow. A deterministic 5,000-frame differential run against the baseline checked per-pixel labels and persistent IDs, region statistics, next ID and overflow with changing masks, dimensions, tracking and connectivity.
