# Video manual navigation contract (P0a)

Status: **preparation only** — defines the binding data format, URL/redirect
rule and file ownership for Wave 2 (P1a/P1b/P1c, see consensus #43/#135 in
the "Dokumentation aufräumen" thread). No content migration is performed by
this task. P1a, P1b and P1c must follow this contract; changes to the schema
itself go back to the thread first.

## 1. Scope

Covers the Video manual pilot only (`video/docs/`). The schema is written so
the shared template (`shared/kit/docs/`) can later reuse it for Audio and
Link without another breaking change, but Wave 2 only touches Video.

## 2. Current architecture (read-only findings)

- `video/docs/manual.json` declares only 3 static pages (`start`, `ffmpeg`,
  `mp4`). All ~66 module chapters, the SDF workshop lessons and the guided
  tutorials are generated at runtime in `video/docs/hooks.js`
  (`pages.push(...)` around line 995) from data assembled by
  `video/docs/prepare.py` out of `video/docs/chapters.txt`,
  `video/docs/tutorials/guides.json` and the `docs/sdf/` workshop patches.
- The sidebar is rendered by the shared, product-agnostic
  `shared/kit/docs/manual.js` (`boot()`, line ~584): it prints a **flat**
  list of `<a>` tags and inserts a `<b>` group header whenever a page's
  `group` string differs from the previous page's `group`. There is no
  collapsing, no nesting and no "active group opens automatically" behavior
  today — this is exactly what grows unwieldy per the thread topic.
- `manual.js#go()` (line ~457) resolves `location.hash` by a **plain
  `id` match** against `state.pages`. There is no redirect/alias mechanism:
  an unknown id silently falls back to the home page. This matters because
  `plugin.json`'s `modules[].manualUrl` hardcodes `…/video/#<slug>` for every
  module and ships inside already-installed plugin builds — those links
  cannot be changed, only the page that answers them.
- Every module page's `id` is today identical to the Rack module `slug`
  (verified for `Fractal`, `DistanceField`, `Scenes`, `Blend`, `BlendPlus`,
  `Mesh`, `MeshCV`, `ShaderCult`, `ShaderCultCV`, `VideoSend`, `VideoReceive`
  in `plugin.json`). This id **is** the public contract with Rack's
  right-click "Manual" action and must not change for an existing module.
- `chapters.txt` `#Category` headers (e.g. `Generators`, `Mixing`,
  `Masks & distance`, `Spatial`, `Temporal`, `Processing`, `Color &
  channels`, `Signal conversion`, `Signature effects`) are the current,
  de-facto functional grouping and map 1:1 to today's `group` string.
- `shared/kit/docs/build_manual.py`, `shell.in.html`, `manual.css` and
  `manual.js` are shared by Audio, Link and Patchport too — any change there
  affects all manuals, not just Video.

## 3. Binding page metadata schema (v1)

Every page object pushed into `pages[]` (statically in `manual.json` or
dynamically in a hook) carries this metadata. Fields marked **existing**
already work today and are unchanged; fields marked **new** must be read by
the P1a menu/search engine and are otherwise ignored by the current
renderer (safe to add before P1a lands).

| Field | Status | Type | Required for | Meaning |
| --- | --- | --- | --- | --- |
| `id` | existing | string | all | Stable slug. For `kind:"module"` MUST equal the module's `plugin.json` slug and never changes. |
| `name` | existing | string | all | Link text / page title fragment. |
| `kind` | **new** | enum | all | `"module"` \| `"family"` \| `"overview"` \| `"concept"` \| `"workshop"` \| `"reference"` \| `"start"`. Selects the menu section and the content template. |
| `menuSection` | **new** | enum | all except `start` | `"fundamentals"` \| `"modules"` \| `"workshops"` \| `"reference"` — the 3 top-level tree branches from consensus #43. |
| `menuGroup` | **new** (replaces free-form `group`) | string | `module`, `family`, `overview` | Second tree level: the functional group (today's `chapters.txt` categories) for modules, or the workshop track label for workshops. Keep the existing `chapters.txt` category names verbatim so no content is reclassified at this stage. |
| `family` | **new** | string (page id) | only when bundled | Set on a `kind:"module"` page only if it is merged into a shared family page. Value is the family page's `id`. Per consensus #43 this is only allowed when parameters, patch points and operating logic are identical and only form factor/channel count differs. |
| `comparisonGroup` | **new** | string | optional | Groups pages that share one function but keep separate reference pages (consensus #43 default case). Drives a compact comparison table on the group/function overview page. |
| `task` | **new** | string[] | optional, `module`/`family` | Controlled vocabulary for the Video task overview (`"generate"`, `"edit"`, `"mix"`, `"output"`). A page can list more than one task. |
| `signalType` | **new** | string[] | optional | Subset of the existing cable-color vocabulary (`"video"`, `"mask"`, `"sdf"`, `"channel"`, `"vector"`, `"cv"`, `"audio"`, `"pitch"`, `"timing"`). Links back to the Grundlagen signal-type chapter. |
| `workshopTrack` | **new** | enum | `kind:"workshop"` | `"intro"` \| `"audio"` \| `"video"` \| `"crossover"` (crossover = audiovisual/cross-cutting, e.g. Drift + Score). |
| `workshopTags` | **new** | string[] | optional | Free topical tags so one workshop is findable from another track without duplicating it (consensus #43 item 3). |
| `shortDescription` | **new** | string, ≤140 chars | `module`, `family`, `overview`, `workshop` | Used for menu tooltips, overview cards and search result subtitles. |
| `redirects` | **new** | string[] | only on `family` pages (or any page absorbing another id) | Every module `id` this page now answers for. The engine must resolve `#<redirect>` and `#<redirect>/<pin>` to this page. |
| `group` | existing, **deprecated** | string | — | Kept temporarily for the current renderer; superseded by `menuGroup`/`menuSection`. P1a removes it once the new renderer ships; do not add it to new pages. |

Everything presentation-related (`image`, `points`, `pinMode`, `w`/`h`,
`markerEdges`, `keywords`, `hiddenInNav`, …) is unchanged and out of scope
for this contract.

### 3.1 Example dataset

Illustrative, not a migration decision — P0b's content audit remains
authoritative on which modules actually become `family`/`comparisonGroup`
pages. These examples only prove the schema is implementable with real data.

```jsonc
// Standalone module, unchanged behavior.
{
  "id": "Fractal", "kind": "module",
  "menuSection": "modules", "menuGroup": "Generators",
  "task": ["generate"], "signalType": ["video"],
  "shortDescription": "Fly around ten raymarched fractal families with CV camera motion."
}

// Two modules with the same function, kept separate (consensus #43 default):
// shown together on the "Mixing" group overview as a comparison, not merged.
{
  "id": "Blend", "kind": "module",
  "menuSection": "modules", "menuGroup": "Mixing",
  "comparisonGroup": "layer-mixing", "task": ["mix"], "signalType": ["video", "mask"],
  "shortDescription": "Compact A/B fader with eleven blend modes and a luminance mask."
}
{
  "id": "BlendPlus", "kind": "module",
  "menuSection": "modules", "menuGroup": "Mixing",
  "comparisonGroup": "layer-mixing", "task": ["mix"], "signalType": ["video", "mask"],
  "shortDescription": "Eight-layer RGBA mixer with group buses, inserts and opacity CV."
}

// Base module + CV expander: NOT a family page (different function/role),
// cross-linked instead via comparisonGroup.
{
  "id": "ShaderCult", "kind": "module",
  "menuSection": "modules", "menuGroup": "Signature effects",
  "comparisonGroup": "shadercult-bank", "task": ["generate"], "signalType": ["video", "cv"],
  "shortDescription": "Shadertoy-compatible GLSL studio with 2-pass buffer and GPU sound."
}
{
  "id": "ShaderCultCV", "kind": "module",
  "menuSection": "modules", "menuGroup": "Signature effects",
  "comparisonGroup": "shadercult-bank", "task": ["generate"], "signalType": ["cv"],
  "shortDescription": "Chainable CV expander for Shader Cult: 8 extra CV ins/outs per bank."
}

// Plausible family-page candidate: same pad UI/behavior, only pad count differs.
// Subject to confirmation in P0b's inventory before P1b implements it.
{
  "id": "Scenes", "kind": "family",
  "menuSection": "modules", "menuGroup": "Project & playback",
  "task": ["generate", "edit"], "signalType": ["cv"],
  "shortDescription": "Eight pads that store and recall knob settings, with CV for Drift.",
  "redirects": ["ScenesPlus", "ScenesPlus16"]
}

// Task-based overview page (consensus #43 item 2, large groups only).
{
  "id": "video-generate", "kind": "overview",
  "menuSection": "modules", "menuGroup": "Generators",
  "task": ["generate"],
  "shortDescription": "Every module that produces a picture from scratch."
}

// Workshop with cross-track tags instead of duplication.
{
  "id": "sdf/ghost", "kind": "workshop",
  "menuSection": "workshops", "workshopTrack": "video",
  "workshopTags": ["distance-field", "masking", "sdf"],
  "shortDescription": "Turn a silhouette into a signed distance field and shape its edge."
}
```

## 4. URL & redirect contract

1. **A module page `id` never changes once published.** It must stay equal
   to the Rack module slug forever, because `plugin.json` and every
   already-installed Rack build hardcode `…/video/#<slug>`.
2. Existing `#slug` and `#slug/<pinIndex>` fragments keep working
   indefinitely, including through a family merge.
3. To merge module `X` into family page `F`, add `X` to `F.redirects`.
   `manual.js#go()` must then resolve `#X` and `#X/<pin>` as if the hash had
   been `#F` (same page, same point index space) **before** falling back to
   the home page. This resolution logic is new and owned by P1a (see §5);
   P1b may not create a family page that merges existing slugs until it
   ships and is verified, since until then those links would silently land
   on the home page instead of 404-ing loudly.
4. New pages that are not module slugs (`overview`, `concept`, `reference`,
   workshop ids) are free to choose any id, but once published are subject
   to the same no-rename rule, since they may be linked from
   `crossLinks`/search/deep links.
5. Sidebar position (which `menuSection`/`menuGroup` a page lives under) is
   independent of its `id`/URL and may change freely — consistent with
   consensus #43 ("Seitenadressen bleiben unabhängig von der Position im
   Menü stabil").

## 5. File/directory ownership matrix (Wave 2)

Goal: zero file-level overlap between P1a, P1b and P1c so the three branches
merge without conflict resolution. Shared/central files are touched **only**
by P1a; P1b and P1c add new, additive files instead of editing the existing
`hooks.js` module/overview sections in place. Wiring the new files together
(updating `manual.json`'s `hooksJs`/`pages` glue and removing the old inline
sections of `hooks.js`) is deferred to Wave 3 integration (P2), matching
consensus #135 ("Eine Person integriert alles, verdrahtet zentrale
Dateien").

| Owner | Exclusive write scope | Must not touch |
| --- | --- | --- |
| **P1a** (Technik) | `shared/kit/docs/manual.js`, `shared/kit/docs/shell.in.html`, `shared/kit/docs/manual.css`, `shared/kit/docs/build_manual.py` (collapsible tree, auto-expand, search, metadata/redirect processing); new fixtures under `shared/kit/docs/fixture/` to test the schema in isolation | `video/docs/**` content, `video/docs/manual.json`, `video/docs/hooks.js` |
| **P1b** (Video-Referenzen) | New file(s) for module/family reference content, e.g. `video/docs/modules/*.md` or a new `video/docs/hooks-modules.js` (additive — does not replace the existing generator loop in `hooks.js` yet); metadata additions (§3) attached to the data it owns in `video/docs/prepare.py`'s `db`/`streams` construction, `video/docs/chapters.txt` | `shared/kit/docs/**`, the existing module-page-building block in `hooks.js` (lines ~986–1005), `video/docs/manual.json` |
| **P1c** (Übersichten & Workshops) | New file(s) for task-based overview pages and workshop/function comparison tables, e.g. `video/docs/hooks-overview.js`; workshop track/tag taxonomy; `video/docs/tutorials/guides.json` structure | `shared/kit/docs/**`, `video/docs/hooks.js`'s module loop, `video/docs/manual.json` |
| **Frozen during Wave 2** (edited only at integration) | `video/docs/manual.json`, the existing combined logic in `video/docs/hooks.js` (`pages.push` calls and the module loop), `shared/kit/docs/products.json` | — |

Notes:
- `video/docs/prepare.py` is split by concern in practice (module `db`
  dict vs. `streams` dict vs. tutorials/lessons); P1b should only add
  metadata to entries it owns and avoid reformatting the whole file to
  reduce diff overlap with P0b's parallel inventory reads.
- If P1b or P1c discover they need a schema field not listed in §3, they
  raise it in the thread rather than extending the schema unilaterally
  (consensus #135: "Schema-Änderungen vorab im Thread abstimmen").

## 6. Dependencies & integration order

1. **Wave 1 (done/parallel):** P0a (this document) + P0b (content/module
   inventory) — both read-only.
2. **Wave 2 (parallel, conflict-free per §5):**
   - P1a builds the collapsible menu, search and the `redirects` resolver
     against the schema in §3, validated with synthetic fixture data (not
     real Video content yet).
   - P1b authors module/family reference content as new, additive files,
     tagging each page per §3. It must not actually declare a `family`
     page with `redirects` in a way that ships before P1a's resolver is
     available — use a feature draft / TODO marker until integration if
     needed.
   - P1c authors the task-based overview pages and workshop
     track/tag structure as new, additive files.
3. **Wave 3 (P2, integration):** one person merges all three branches,
   wires `video/docs/manual.json` (`hooksJs` order) and the old `hooks.js`
   module loop to the new files, deletes superseded inline code, then runs
   the acceptance checks in §7.

## 7. Acceptance / verification criteria

To be run at Wave 3 integration (not part of this task):

- The three practice checks from consensus #43: find a known module
  directly; find an unknown module via its task; reach a working example
  patch from there.
- `python tools/local_manuals.py --check` (all manuals, not just Video,
  since §5's shared files affect Audio/Link/Patchport too).
- `node shared/kit/docs/check_manual.cjs --site _site --offline "Signal
  Cult - Visual Manual.html"` at 390 px and 1440 px.
- Every pre-existing `#<slug>` and `#<slug>/<pin>` URL from `plugin.json`'s
  `manualUrl` list still resolves to the correct content (spot-check family
  pages' `redirects` explicitly).
- Sidebar: at most 3 tree levels, active branch auto-expanded, search still
  covers the whole manual.

## 8. Open risk flagged for the thread

The redirect resolver (§4.3) is a new behavior, not just a refactor — until
P1a ships and verifies it, no family page may go live. Wave 2 branches can
still be developed in parallel; only the final *enabling* of any
`redirects` array in production content is gated on P1a's resolver,
confirmed at Wave 3 integration, not before.
