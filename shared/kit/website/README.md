# Shared website components

Both landing pages use `landing.render`. The caller owns page copy, navigation, metadata and section order. The kit supplies the header, footer variants, hero readout, fonts, base CSS, metadata markup, tour and download dialog. Legal links and the optional YouTube player are also shared with manuals.

Run `python -m unittest kit.website.test_landing` from `shared/`. Rebuild Docs with `python build_site.py --sync-root --site _site`. Edit the loader here and the WebGL source in `shared/tour/`. Treat `shared/assets/tour.js` as generated.

An external builder can run `python -X utf8 -m kit.website.landing` from `shared/`. Pass a JSON object with `pages` (file names mapped to UTF-8 templates), `metadata` (title, description, image, alt and optional dimensions), `navigation`, `year` and `projectLinks` on stdin. The result is a JSON object of rendered pages. Only pass trusted templates. Keep external source files outside the repository.

Use `@@DOWNLOADS@@` independently of `@@TOUR@@`. Load the tour module only on pages that include the tour. Keep the four installers available before and after platform detection. Only request platform hints on explicit activation. Load YouTube only after consent and leave playback paused.

Install the build dependency with `python -m pip install markdown-it-py==3.0.0`. The tour renders CommonMark without raw HTML and embeds the 3D attribution and local license texts at build time. Keep `CREDITS.md` and the referenced files under `shared/assets/3d/`. Run `node kit/website/check-downloads.cjs http://127.0.0.1:8776/` to check platform suggestions without contacting download servers. Run `node tour/check-credits.cjs http://127.0.0.1:8776/` against a local build to check both dialog levels, focus and scroll restoration.
