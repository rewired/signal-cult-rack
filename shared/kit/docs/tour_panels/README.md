# Manual tour panels

[Signal Cult for VCV Rack](https://docs.signal-cult.works/)

The manuals use checked-in SVG files under each product's docs tree. Normal site and offline builds only need those files. Edit the native panel or the generator to change a drawing. Keep the coordinate system at 380 Rack units high. Intrinsic image dimensions use twice the Rack size for the existing marker and zoom checks.

## Refreshing the drawings

On Windows, start with a local combined build of the matching checkout. Set RACK_DIR to the Rack SDK, NODE_PATH to the workspace's tools/browser-testing/node_modules and BROWSER_EXE to the Chromium executable. Put MinGW g++, Python with fontTools and Node on PATH. From the repository root run

    python shared/kit/docs/tour_panels/record.py "D:/Program Files/VCV"
    python tools/local_manuals.py --check audio link video

Use a development checkout with matching object files. The recorder accepts an optional second path to such a build. It links a separate test DLL and opens a Rack test window with a disposable user directory under build/tour-*. It never installs the test DLL. Keep the draw folder for iteration. To repeat just the browser export run

    python shared/kit/docs/tour_panels/export.py build/tour-EXAMPLE/draw "D:/Program Files/VCV"

The host records widget geometry and the plugin's NanoVG calls in both themes. The exporter uses native faceplates, the kit's vector branding, label positions and measured text lengths. Chromium assembles the layers and socket graphics with panel.js. The host also writes fonts.tsv next to the draw logs. Keep these files together because the numeric font handles depend on loading order.

Each SVG embeds renamed WOFF subsets of the fonts used for its labels. Rack supplies DejaVu Sans, Nunito Bold, Share Tech Mono and DSEG7 Classic Mini Regular. The kit supplies Oxanium SemiBold. Each subset retains the original attribution and includes its licence in the font name table. The exporter converts FontStash ascender and descender metrics to SVG sizes and baselines. Screw angles and live readouts can vary between runs. Review diffs before committing regenerated files.

Link example connections, readouts, switch caps and lights are illustrations. No partner session is required. Plate's aspect ratios use the same label geometry as the video hook. Its moving picture remains a separate clip. Other media, including lessons and patch examples, retain their own assets. SVG panel controls are illustrations under the tour markers. The Filter Cult lab has its own interactive controls.

Review both themes after UI changes. Extend drawing.py if the native UI adds a new drawing primitive. Check new Rack-provided widgets separately because their implementation lives outside the plugin. Never use a bitmap fallback in a panel.

## Shared Kit controls

Rebuild the matching panel code and run the recorder after changing a control, spacing, font or icon. A normal manual build consumes the saved illustrations and does not record Rack. The recorder stages the panel icons from the build. Its Windows linker wrapper records tinted 960-unit Material paths, including holes, at their native transform. The exporter writes these as vector paths with the class `panel-icon`. Keep the font baseline and icon coordinates from the same trace. Verify the resulting Light and Dark assets against Rack at 100%, including the narrowest selectors. Patchport currently uses separate Rack captures.

The VectorSvg preview is a separate OpenGL surface. The exporter places the original Signal Emblem preset from svg_document.hpp inside the recorded preview bounds. If the default preset or canvas scale changes, verify this illustration against Rack in both themes.

## Panel titles

Record the title and signet from the same Rack build as the controls. Use the Shared Kit `PanelBrand` ink in both manual formats and on 3D panel textures. Light uses `#141414` and Dark uses `#f4f4f4`. The Oxanium SemiBold title is 12.2 Rack units high with its baseline at y = 25.3. Leave 7 units between the signet and text. Keep the dedicated Broken FM, Raster Rupture and CRT Sim wordmarks and the three Plate layouts.

Run `python tools/local_manuals.py --check audio video` after refreshing the drawings. It checks the Drift views and standard Video titles before building the manuals. Compare both themes with Rack at 100% and check Bridge beside the THEIA label. Rebuild the website tour bundle if its canvas print changes.
