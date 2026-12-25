# Signal Cult Score — a modular composition environment

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Development plan](PLAN.md)

## Current Rack routing

Open [Three Inputs.score](Three%20Inputs.score) in Studio with **Open Score**. The three physical banks `(poly-in 1)`, `(poly-in 2)` and `(poly-in 3)` feed A, B and C independently. SOURCE selects `in` on F. Use `(cv-in 7 3)` for CV jack 7, channel 3. Omitting the channel selects channel 1. The left expander adds Poly 2 and 3, CV 5–12 and Gate 1–8. The right expander adds E–H, CV 5–12 and TRIG 5–12.

Apply or revert any code draft before using **Save Score As**. Files contain up to 32 KB of UTF-8 program text. Save your Rack patch for wiring and performance settings. See the [migration notes](../../CHANGELOG.md#unreleased) before loading older work.

## Original design

**Design proposal 0.1.** Score is a proposed module inside SignalCult. All controls, syntax, limits and protocols below are design targets. The [P3 lab](P3.md) and [P4 Studio](P4.md) implement a subset under the model ID `Score`. See [research notes](PROVENANCE.md) for implementation boundaries. The first instrument should be useful with an ordinary polyphonic synth, even in a patch with no Drift or Video.

## 1. Play a chord and hear the next decision

Play D4, F4 and A4. Release F first. The editor shows three overlapping notes with three velocities and the shorter middle voice. Press **Keep** to turn that performance into a motif. In Patch, split the motif into two branches. The first repeats the lowest note an octave below. The second answers with the top voice in reverse rhythmic order. Listen through polyphonic outputs before sending anything to Drift.

Now bring in two more instances. A Director remembers the performance and passes a motif and a tension curve to Music and Image. Music gradually adds voices. Image uses the number of held notes to reveal a layer and the register to move it. Release the chord. The live layer fades, while the saved phrase continues. Freeze the Director and change only Image. The musical phrase should remain identical.

```mermaid
flowchart LR
  Keys["Keyboard or sequencer"] -->|poly V/OCT, GATE, VEL| D["Score · Director"]
  D -->|motif, section, tension| M["Score · Music"]
  D -->|held notes, section, tension| V["Score · Image"]
  M -->|scheduled patterns| R["Drift · tracks 1–8"]
  M -->|poly notes| S["Rack synth"]
  R --> S
  V -->|opacity CV| B["Video · Blend+"]
  V -->|section pulse| X["Video reset input"]
  B --> O["Monitor / take"]
```

These are three patches for the same module. An instance can receive, transform and publish simultaneously. Roles have no special privileges. One instance can do all three jobs. Splitting them lets the performer replace a visual interpretation without rewriting the piece. Score supplies musical decisions and control signals. Sound synthesis and image rendering stay in their respective Rack modules.

### Three ways to perform

| Mode | What happens | Who keeps the result |
|---|---|---|
| Send | Preview a finite selection, approve its mapping and copy it once. Apply while stopped or at an agreed bar. | Drift keeps a normal editable pattern after Score is removed. |
| Conduct | Schedule successive windows and cues. A highlighted destination shows what Score currently owns. | Drift keeps its saved patterns underneath a temporary performance layer. Release restores them at a boundary. |
| Evolve | Generate the next window from committed history, inputs and a seed. Audition, freeze or keep a generation. | Score keeps the rules and explicitly saved generations. Conduct or direct CV performs them. |

Send is explicit. Editing, loading and connecting never overwrite a target. Freeze holds the last complete generation while the transport continues. Stop drops gates. Reset cancels queued work, clears transient history and returns to beat one without deleting kept material.

## 2. A rack inside Rack

Open **Edit** from the panel. Keep transport, current position, active revision, draft errors and destination status visible in every view. Closing the workspace leaves playback intact. The inner rack hosts typed Score operations. It does not instantiate arbitrary Rack plugins.

| View | Main action | Connection to the other views |
|---|---|---|
| Patch | Drag nodes from a searchable browser, connect named ports, inspect a value or audition a branch. | Select a node to highlight its source expression and generated events. |
| Code | Write the same graph as Score text, paste an OMN phrase and inspect diagnostics. | Jump to the offending node or time range. Keep a broken draft editable. |
| Timeline | Arrange sections, repeats, curves, cues and target windows in bars and beats. | Dragging an endpoint edits the corresponding section or curve declaration. |
| Notation | Inspect voice lanes, velocity, gate duration, input channel and quantization error in a piano roll. Add staff display later. | Edit literal notes directly. For a generated note, jump to its rule or make an editable copy with **Keep**. |
| Performance | Expose selected controls as eight macros, recall scenes, freeze a branch and watch input activity. | Show the source, effective value and next scheduled change for each macro. |

**Editing contract.** Keep one versioned document with stable node and port identities, typed edges, literal material, form and parameter bindings. Keep canvas positions, collapsed groups and zoom as editor metadata. Preserve comments and source spans with a syntax tree. A graph edit rewrites the smallest affected form. An ambiguous text rewrite creates a new identity and flags unresolved bindings. A single undo restores both views. Never replace a draft with generated text while it contains errors.

**Example group.** Select Chord → Voice Lead → Invert, expose Root, Tension and Voices, and save as *Gothic Harmony*. A new instance starts with independent memory and seed. Store its definition in the patch. Library updates require explicit adoption with a port diff. Prevent recursive expansion. Enter a group by double-click and return through breadcrumbs. A group boundary adds no musical delay.

| Node family | First useful set | Later experiments |
|---|---|---|
| Material | Poly In, Held, Capture, Motif, OMN, Keep | Phrase recognition, harmonic analysis |
| Music | Lowest, Highest, Transpose, Reverse, Stretch, Split Voices | Voice leading, inversion, canon, counterpoint, interleave |
| Generation | Seed, Chance, Euclidean, Rotate | Markov chains, fractals, cellular automata |
| Development | Repeat, Variation, Thin, Morph | Fragmentation, recombination, repetition avoidance |
| Time and memory | Clock, Section, Curve, Every, Delay, Store, Recall | Conditional form, history queries |
| Control | Map, Clamp, Compare, Switch, Merge, Smooth | Vector paths, palette interpolation |
| Connections | Publish, Receive, Poly Out, CV Out, Pulse Out, Drift | Typed Video controls after replay validation |

## 3. Polyphonic notes are source material

Follow [Rack polyphony](https://vcvrack.com/manual/Polyphony) and [voltage conventions](https://vcvrack.com/manual/VoltageStandards). A note needs a pitch and an onset. A bare pitch cable cannot tell us whether a performer is holding a key.

| Port | Proposed behavior |
|---|---|
| V/OCT IN | 1–16 lanes, C4 at 0 V, one octave per volt. Preserve fractional semitones. Pitch determines voice count. |
| GATE IN | Independent Schmitt gates per lane, high at 1 V, low at 0.1 V. A mono gate explicitly plays all pitch lanes together. Missing lanes on a shorter poly gate stay low. |
| VEL IN | Sample 0–10 V on attack and normalize to 0–1. Mono broadcasts. Missing lanes default to 0.8. Zero is a valid velocity. |
| CAPTURE | With no gate cable, sample all pitch lanes on a button or trigger, using a declared duration, initially one beat. Never infer attacks from wobbling CV. |
| V/OCT, GATE, VEL OUT | Up to 16 aligned lanes. Hold pitch and velocity between attacks, gates at 0 or 10 V. Keep voice indices stable until release. |
| Optional expression | Later add pressure and continuous pitch trajectories as separate lanes. Keep the original attack pitch. |

**Live** follows attacks and releases. **Latch** remembers the last chord until the next attack group or Clear. **Record** stores a bounded interval with independent durations. **Learn** derives a pitch collection, rhythm or register from a take. Show the observed notes and let the player choose the root. A pitch collection can have several plausible interpretations.

Assign an event identity from input, lane and attack counter. Preserve two unisons on different lanes. Sample pitch on the rising edge by default. A pitch change under a held gate creates no new attack. Offer a configurable input alignment delay for sequencers with skewed cables. Group attacks within a proposed 12 ms window only in the Chord node. Keep raw timestamps and immediate monitoring independent of grouping. Show the extra latency.

On a falling edge close that lane alone. On cable loss, channel shrink, stop, bypass or reset, release affected voices and cancel pending attacks. Re-arm held gates only after low to avoid phantom attacks. Clip still-held notes at the end of a capture and mark them as clipped. Preserve the raw take before quantizing a copy. Invalid voltages flag their lane and release its gate. When output exceeds 16 simultaneous notes, reject the arrangement in preview or require an explicit voice-stealing policy for live use. Report steals and emit a low interval before reusing a lane.

### Reference performance

At 120 BPM and 48 kHz one quarter spans 24,000 samples. Use half-open intervals. Three attacks land on sample zero.

| Lane | Pitch voltage | Velocity | Release sample | Expected duration |
|---|---|---|---|---|
| 1 | 2/12 V | 8 V | 48,000 | D4, two beats |
| 2 | 5/12 V | 5 V | 12,000 | F4, half a beat |
| 3 | 9/12 V | 7 V | 24,000 | A4, one beat |

Held count steps through 3, 2, 1, 0. Map count divided by three to 0–10 V and obtain 10, 6.67, 3.33, 0 V before smoothing. The saved motif still has three notes. Changing the chord grouping window must leave all three release times intact. This one fixture drives the input, graph, notation, routing and Video tests.

## 4. Score language and OMN exchange

Use a small declarative language with parenthesized forms. Score parses data and a fixed registry of operations. There is no embedded Common Lisp evaluator, arbitrary file access or execution of pasted programs. Opusmodus users evaluate their algorithms there and paste the resulting notation. See the [Opusmodus manual, section 14.3](https://opusmodus.com/docs/manual/Opusmodus-Manual.pdf#page=96) and [Introduction to OMN](https://opusmodus.com/media/pdf/Introduction%20to%20OMN%20The%20Language.pdf).

### Start with one bar

```lisp
(score "Answer"
  (meter 4 4)
  (tempo 120)
  (seed 1984)
  (let theme (omn "q d4 mp e f4 a4 q c5 f -q"))
  (let answer (transpose -12 (reverse theme)))
  (out poly A answer))
```

The source plays D4 for a quarter, F4 and A4 for an eighth each, C5 for a quarter, then a quarter rest. Reverse mirrors each interval around the end of the bar, including silence. The answer starts with a quarter rest, then C4, A3, F3 and D3. The velocity travels with the note. On the canvas this is OMN → Reverse → Transpose → Poly Out. Changing −12 to −7 edits the same argument as turning the Transpose control.

**OMN import profile A.** Accept a flat phrase with optional outer parentheses. Require an initial explicit duration. Support w, h, q, e, s, one augmentation dot, negative rests, octave-qualified natural, sharp and flat pitches such as c4, fs4 and bb3, and concatenated equal-duration chord tones such as d4f4a4. A following pitch inherits the previous positive duration. Silence does not change it. Dynamics persist, starting at mf. Apply stacc to its event alone. Treat these as proposed import rules and verify each against exported Opusmodus fixtures before claiming compatibility.

| Score interpretation | Proposed mapping |
|---|---|
| pp, p, mp, mf, f, ff | 0.20, 0.35, 0.50, 0.65, 0.80, 1.00 normalized velocity |
| stacc | Sound for half the event span. Keep the next onset fixed. |
| Equal attacks with different releases | Preserve separate voices. Export separate synchronized phrases when possible. |
| Tuplets, ties, grace notes, unsupported attributes | Show location, token and suggested correction. Expand the profile only with fixtures. |

Export canonical explicit durations and dynamics. Compare parsed event lists after reimport. Show a loss report for velocity rounding, microtones, overlapping voices, timing and articulation. Block strict export if values cannot survive. Preserve the native document and raw capture. A Score program and a flattened OMN phrase have different scopes.

### Three cooperating documents

These examples specify proposed behavior for integration tests. Bind named inputs in the routing inspector. Each block runs in a separate Score. The Director owns time. A four-bar capture is kept as a loop after recording finishes.

```lisp
(score "Director"
  (meter 4 4)
  (tempo 78)
  (seed 1984)
  (let keys (poly-in 1))
  (let theme (capture keys (bars 4)))
  (section emergence 32)
  (section structure 48)
  (section collapse 32)
  (section silence 16)
  (let tension (curve (0 0.10) (32 0.25) (80 0.85) (112 1.00) (128 0.00)))
  (publish material theme)
  (publish live (held keys))
  (publish pressure tension)
  (publish part (current-section)))
```

```lisp
(score "Music"
  (receive material motif)
  (receive pressure value)
  (let bass (transpose -12 (lowest material)))
  (let reply (thin (reverse (highest material)) pressure))
  (out drift A 1 bass)
  (out drift A 2 reply))
```

```lisp
(score "Image"
  (receive live chord)
  (receive pressure value)
  (receive part section)
  (let opacity (clamp 0 1 (divide (count live) 3)))
  (out cv 1 opacity)
  (out cv 2 pressure)
  (out pulse 1 (changed part)))
```

Route Director.material and Director.pressure to Music. Route Director.live, Director.pressure and Director.part to Image. Bind Music's A to an opted-in Drift. Connect Image CV 1 to Blend+ layer opacity, CV 2 to a second modulated control and Pulse 1 to a deliberately chosen reset. A section change can reset a visual effect without resetting the composition.

### Reading and validating a program

```ebnf
document    = "(" "score" string declaration* ")" ;
declaration = "(" ("let" name expression | "receive" name type
            | "publish" name expression | "out" target expression
            | "meter" integer integer | "tempo" number | "seed" integer
            | "section" name integer) ")" ;
target      = ("poly" | "cv" | "pulse") integer | "drift" name integer ;
expression  = name | number | string | "(" operation expression* ")"
            | "(" number number ")" ;
```

Names start with a letter, followed by letters, digits or hyphens. Names are case-sensitive. Numbers are signed decimal literals using a dot. Strings use double quotes and backslash escapes. Lines beginning with two slashes are comments. Resolve local definitions once, reject duplicate names and infer types before scheduling. Validate arity, ranges, division by zero, unknown operations, cycles and destination conflicts. A diagnostic links source line, node, port and affected bars.

| Form | Meaning |
|---|---|
| poly-in, held, capture | Input bank to note stream, active multiset or finite motif. Capture begins on an armed downbeat. Publish the last completed motif until a new one commits. |
| lowest, highest | For each interval between attacks and releases, choose the extreme sounding voice. Coalesce adjacent intervals from the same event. Keep silence. |
| transpose, reverse, stretch | Semitone offset, interval reflection, positive rational time scaling. Preserve expressive data. |
| thin | Second argument is retention probability in [0,1] sampled at the scheduled onset. 0 removes all attacks, 1 keeps all. Preserve elapsed time. |
| section, curve | Sections concatenate in declaration order. Curve points use zero-based bar offsets and linear interpolation. Hold endpoints outside the range. |
| count, divide, clamp, changed | Count active voices including unisons, divide by a nonzero scalar, limit a value, or emit one pulse per change after initialization. |
| out, publish, receive | Write a local destination, expose a typed output, or declare an input that requires a route. |

Use rational beats internally and a separate integer sample clock for captured performance. Keep pitch, onset, duration, velocity, voice, articulation and origin on every note. Retain the motif span independently from its final sounding note. Future forms for scheduled evolution, reusable groups and conditions must have graph equivalents before entering editable syntax. Candidate example for a later version is `(every (bars 8) (evolve theme))`. It is outside the initial grammar.

## 5. Connections and time

**Rack cables** carry voltages, gates and triggers. **Named routes** carry structured data between freely placed instances in one Rack patch. **Adjacent expanders** are an optional transport for matching capabilities. No LAN service, external account or global bus is required. The same destination cannot be driven twice by enabling the adjacent path.

Use stable module ID, port key, direction, schema version and type for both endpoints. Names are display labels. Show a patch-wide route list with source, target, type, last revision, latency, clock owner and state. Selecting an edge locates both modules. Rename is safe. On duplication, allocate fresh identities and leave external writes unarmed. Remap internal routes only when the complete copied group can be identified. A missing endpoint stays visibly unresolved until rebound.

| Payload | Semantics on loss |
|---|---|
| Value, curve, pitch, scale | Indicate stale state and return to the declared local default. |
| Trigger, gate, live notes, chord | Cancel queued attacks, release owned gates and clear held voices. |
| Motif, rhythm, sequence, section, seed | Keep explicitly copied material. Stop new scheduled writes and mark the last received revision. |
| Later color, palette, vector | Require declared units, color space and range. Route through a validated Video adapter. |

One publisher may feed many receivers. Each input has one writer. Combine sources through an explicit Merge node with a chosen operator. Reject mismatched types. A Chord requires an explicit Lowest or Highest before a scalar pitch input. Show the offending path on an instantaneous cycle. A Delay of at least one scheduling tick or a previous-phrase Memory makes feedback causal. An initial value is mandatory.

**Timing contract**

1. Choose one transport owner for each connected performance. Use internal tempo or an external clock with declared pulses per quarter. A follower inherits meter, epoch and bar origin. Drift may supply timing when explicitly selected. Status never becomes a second musical writer.
2. Stamp updates with schema, sender, epoch, sequence, target time, kind and bounded payload reference. Ignore duplicates and stale epochs. Resolve equal timestamps in the order reset, release, section and control changes, note attacks. Use stable source and event IDs to break ties.
3. For live inter-module data, read a completed previous sample snapshot per hop. Test independence from engine thread order. Show accumulated delay. For scheduled phrases, prepare ahead and commit against the same future sample at each endpoint. Without sufficient lead time, defer the whole affected window, show Late and retain the prior valid version.
4. Reset advances the epoch, cancels pending commits and reinitializes random streams. Clock loss holds position after a configurable timeout and closes gates. Resume only on a valid clock boundary. A seek rebuilds history from a checkpoint or explicitly requires restart.
5. Seed random choices from document seed, stable node identity, generation and event ordinal. Store the algorithm version. Repainting, adding an unrelated branch or attaching a second consumer cannot consume a random draw.

**Protocol example.** At bar 7 the Director prepares revision 42 for bar 9. Music reports tracks 1 and 2 ready. Image reports its curve ready. The coordinator publishes one commit decision before the deadline. On the downbeat both apply 42. A locked track before commitment rejects the group. A reset invalidates 42. A target physically deleted after commitment cannot participate. Report that interruption and release its routes. This is a local scheduling guarantee, with no promise of simultaneous monitor presentation and audio output.


## 6. Drift adapter

Existing evidence in the local development tree matters for this design.

* [Capture and transport](../../audio/src/drift/capture.inc) sample up to eight external pitches through CHRD and gates through FILL IN. External hits use a fixed 8 V velocity, semitone rounding and a sixteenth-note history grid. This snapshot cannot reconstruct independent note releases.
* [Track settings](../../audio/src/drift/line.hpp) allow 1–64 steps. [Cells](../../audio/src/drift/performance.hpp) store compact pitch, repeats, velocity, probability, timing and gate choices. [Playback](../../audio/src/drift/operations.inc) snaps edited pitches to the active scale.
* [Existing expander handling](../../audio/src/drift/plugin.cpp) and the transport sender expect a Drift neighbor. Preserve Drift-to-Drift transport and scene follow. A Score message needs explicit model and version checks, separate storage and negotiation. Never reinterpret the existing transport buffer as a score.

**Mapping preview.** Choose target, tracks, source interval, step rate and strict or adapted transfer. Show three lanes per voice for source, planned cells and expected playback. List all deviations by bar and beat. Include key, scale, transposition, rotation, probability, groove, morph, active scene and connected CV that could alter playback. Mark external influences that cannot be predicted. Provide a dry audition before approval.

1. Keep input lane assignment where possible. Offer stable pitch ordering or minimum-motion assignment. Reserve tracks explicitly. If a ninth simultaneous voice needs a track, require a second Drift, an explicit reduction or direct poly output.
2. Find an exact common grid within the target rate and length limits. For the Answer source bar, eight eighth-note positions have attacks at indices 0, 2, 3 and 4, with final silence starting at 6. An empty cell after an onset cannot by itself sustain a quarter. Verify gate lengths and repeated attacks separately.
3. Reject strict transfer on unsupported sustains, ties, pitches, velocity, articulation or subdivision. Offer a reviewed approximation, splitting by voice or direct poly playback. For example, a 0 V velocity cannot become Drift's automatic velocity without a warning. A future hold representation needs its own Drift regression suite.
4. Stream longer works in windows of at most 64 steps per track. Four bars fit at sixteenths in 4/4. Compute other cases from meter and grid. Carry a note across a boundary only with verified sustain support. Never retrigger it silently.
5. Preflight locked tracks, local edits and destination revisions again at commit. A conflict preserves the entire local selection. One Send creates one undoable change. Conduct reserves named tracks only. Local takeover cancels future writes to them and reports the change. Standalone Drift behavior remains unchanged.

### A smaller first handoff

Use eight separate eighth notes on one chromatic track with 50% gates, neutral performance settings and 80% velocity. Verify eight attacks, releases, V/OCT and VEL against the requested pattern. Remove Score, save and reload Drift, then compare again. This isolates transfer from the later sustained-note problem.

## 7. Video adapter

Start with real patch cables. [Blend+](../../video/src/blend_plus.hpp) already exposes per-layer opacity CV and a reset input. Use a white layer above black, normal blending, no mask, neutral master, base opacity zero and full positive Influence. Send Image CV 1 from the reference performance. Inspect effective opacity at 1, 2/3, 1/3 and 0 after settling. Check monotonic fading. Compare pixels against a control patch driven by the same recorded voltages. Color processing can make displayed brightness differ from raw CV.

Later, expose a versioned list of typed control destinations with explicit units, ranges, color encoding, alpha and clipping rules. A palette may expand into separate channel controls. Preserve mask, distance and vector semantics. Resolve mapping at the input boundary. Score never passes a texture, widget pointer or shader to a receiver.

Follow the [Video development guidelines](../../video/docs/architecture/SIGNAL-CULT-VIDEO-DEVELOPMENT.md). Keep routing in the graph snapshot using stable module and port identities and existing take wires. Store effective sample-level inputs and intervening events in the existing take lanes. Reconstruct the frame snapshot from project time. Keep images and feedback in independent render state. A take must replay without any running Score, original panels or live fallback. If an event cannot be recorded faithfully, diagnose it and defer that mapping.

Use the renderer's rational frame-to-sample convention. A short pulse between frames must reach the next evaluation exactly once. Two monitors, a repaint and export must not advance history twice. Preserve previous-frame feedback. On pause hold history, on reset initialize it, on seek reconstruct it, and on dropped frames advance required logical steps. Invalidate incompatible history on resize or rate change. Isolate bypassed and reconnected graph revisions.

## 8. Panel, storage and engineering boundaries

**Panel study.** Prototype 24 and 32 HP on the Signal Cult grid before choosing a width. Place poly inputs and timing on the left, a compact graph and status display in the middle and contrasting outputs on the right. Keep RUN above momentary RST. Include Edit, Keep, Send and Freeze. Expose Compose and Evolve on the performance page. Try eight patchable macro slots. Candidate assignments are Density, Tension, Complexity, Similarity, Memory, Chaos, Register and Motion. Label the actual assignment and unit. Offer output choices for chord, root, phrase, section, change, tension and end. Validate space with cables before fixing jack count.

Use the [shared kit](../../shared/kit/README.md), native Base and signed Influence parameters, neutral disconnected rings, live dot and shared Light/Dark geometry. Macro numbers remain stable under renaming. Negative Influence reverses modulation independently of output polarity. A display shows current section, active notes, pending transfer, stale targets and CPU warnings. Every essential action is reachable by keyboard in the editor.

**Document.** Store schema and algorithm versions, source, stable identifiers, groups, literal notes, retained captures, seeds, bindings, layout and macro assignments in patch state. Separate saved content from disposable queues and live voices. Keep the last valid source alongside an invalid draft. On reload start stopped with gates low and pending writes cancelled. Preserve unknown future data in a read-only document. A standalone export includes its group dependencies and a list of unresolved endpoints. No automatic external file reads.

**Engine.** Keep the portable C++17 composition core in Audio initially. Extract reusable interfaces into the shared kit with their consumers. Separate editor transactions, compiler, bounded scheduler and adapters. Parse and validate on a worker. Publish immutable plans through preallocated slots with generation counters. Retire old plans off the audio thread after every reader releases its epoch. Resolve asynchronous UI actions by module ID. Never allocate, lock, perform I/O, invoke a renderer or destroy a large plan in process().

**Initial limits for measurement.** Try 256 expanded operations per instance, 16 nested groups, 4,096 stored note events per working window and 256 queued commands per endpoint. Enforce limits during expansion and preparation. Reserve release and reset capacity separately. On overflow invalidate the affected generation, lower gates via an independent panic flag, show counters and retain the prior valid plan. Stress test before fixing limits. Keep renderer and editor frame rates independent of scheduling.

**Future options.** A browser Score Lab could reuse the deterministic core with test vectors shared with Rack. MIDI or OSC bridges, staff engraving, advanced harmonic inference and external algorithm libraries need separate evaluation. The first release requires no Opusmodus installation. See the [milestones and verification matrix](PLAN.md) for what would actually ship first.

