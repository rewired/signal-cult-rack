# Score development plan

[Signal Cult for VCV Rack](https://rewired.github.io/signal-cult-rack/) · [Concept and language](SCORE.md)

**Local P0–P7 prototype.** Start with [Keynote](P7.md) to play harmony on a keyboard while OMN supplies rhythm and phrasing. Open [Tide](P6.md) for the three-Score audiovisual ensemble. Try [Crossing](P5.md) to copy a phrase from Score into Drift. See [Score Studio](P4.md) for the canvas, code, OMN subset and piano roll. See the [lab and test record](P3.md) for implemented scope, limitations and observed behavior. The remaining milestones are proposed. The first demonstration should answer a musical question. Can one performed chord produce a repeatable musical answer and an independent visual response in two other Scores? Build that path before investing in engraving, a large node library or direct Video routing.

## Milestones

Each row ends in a playable demonstration or a reproducible test. Effort bands are relative. S means one isolated contract, M crosses a subsystem boundary and L requires integration and live testing. Re-estimate after the first input and routing prototypes.

| ID | Depends on | Work and deliverable | Acceptance | Size |
|---|---|---|---|---|
| P0 | — | Freeze event types, time units, capability names, error behavior and a versioned fixture format. Record current Drift and Blend+ baselines. | Review D–F–A, Answer, unison and unsupported transfer fixtures with expected events and CV. Record baseline hardware and timing. | S |
| P1 | P0 | Portable C++17 core, transport, 16-lane capture, held set, bounded memory, Keep and direct poly output. Minimal Rack harness. | Play the reference chord. Preserve three release times and velocities. Replay without Drift, clear every gate after disconnect and reset. | M |
| P2 | P1 | Implement typed graph, stable IDs, seed streams, time and memory, scheduler, compile diagnostics and a small editable Patch view. | Build Poly In → Held → Count → Divide → Clamp → CV Out. Repeated evaluation and repaint produce identical events. | L |
| P3 | P2 | Add patch-local routing, one clock owner, fan-out, route inspector, explicit delay and teardown. Connect Image CV to Blend+ and Music poly output to a synth. | Three freely placed Scores perform the chord demonstration. Image fades as voices release. Removing Image leaves Music unchanged. | L |
| P4 | P2 | Add parser, formatter, typed declarations, OMN profile A, source locations, draft recovery and piano roll. Reconcile Code and Patch edits with undo. | Build Answer visually and from text. Compare events, edit transpose from either view, undo, save, reopen and inspect one unsupported token. | L |
| P5 | P3, P4 | Implement Drift capability negotiation, mapping preview, strict single-track Send and undo. Extend to selected tracks with conflict checks. | Verify eight detached notes, reject an unrepresentable sustain and a ninth voice, preserve protected tracks and existing Drift chains. | L |
| P6 | P3–P5 | Integrate the three example documents, simple sections, curves, panel macros, saved routes, a local test rig and a recorded Video take. | Load stopped, play one chord, retain a motif, send a playable line to Drift and replay the recorded visuals without Score. | L |
| P7 | P6 | Done locally as [Keynote](P7.md). Live harmony, separate rhythm and pitch streams, seeded variation, sections that switch material, articulation as control, swing and genre examples. | Four rigs follow a chord played over MIDI. Existing documents produce identical events. | L |
| P7b | P7 | Conduct with lookahead, multi-window commits, local takeover, Evolve, freeze and seeded checkpoints. Add Timeline and reusable groups. | Run the 128-bar form across multiple windows. Delay one receiver deliberately. No partial pattern, duplicate attack or stale commit after reset. | L |
| P8 | P6 | Evaluate direct typed Video mappings against existing CV and replay. Add only mappings that can be captured faithfully. | Compare live and replay for each added mapping and verify disconnected panels, history, resets and duplicate consumers. | M–L |
| P9 | P6 plus chosen scope | Finalize panel, Performance view, documentation, examples, compatibility notes and platform verification. | Meet release checklist below for the explicitly selected features. Keep experimental features out of the shipped interface. | L |

**First internal demo** ends at P3. **First feature-complete prototype** ends at P6. A first public candidate could use P6 plus P9 with simple section playback, single transfers and conventional Video CV. Conduct, Evolve and direct Video mapping can ship independently after validation. Staff notation, browser lab, OSC, MIDI and advanced algorithms remain separate proposals.

## First implementation sequence

1. Save reference vectors in the Audio test tree. Include human-readable expected note lists, sample offsets and held counts. Add a runner that can process the same vectors with different block boundaries.
2. Implement attack and release pairing, snapshots, clipping, channel shrink, latch and panic. Compare raw capture with quantized copies. Verify that Keep survives reset and transient gates do not.
3. Build a minimal native panel with poly in/out, capture and a lane monitor. Test a keyboard, staggered gates and a poly sequencer. Measure input alignment before choosing the default.
4. Implement the six-node held-count graph and a second branch that repeats a kept note. Benchmark compiled playback before adding the editor.
5. Exercise publication between modules in both engine orders. Show a stale endpoint and deliberately close a feedback loop. Add an explicit Delay, then verify the loop advances once per tick.
6. Replace test consumers with Music and Image. Record a short take with releases between video frames. Demonstrate that Score can be removed for replay.

## Decisions that need evidence

| Question | Starting choice | Test that could change it |
|---|---|---|
| How much input alignment? | Zero for direct monitoring, optional compensation. | Compare pitch and gate paths through unequal cable chains at 44.1, 48 and 96 kHz. |
| How are rolled chords recognized? | 12 ms window in Chord only. | Compare attacks at 0, 6, 12 and 18 ms. Use a half-open window and show grouping latency. |
| Which communication path first? | Patch-local, typed routes. | Prove lifetime and ordering under multithreaded Rack. If unsafe, keep ordinary CV usable and prototype adjacent delivery separately. |
| How wide is the panel? | Mock up 24 and 32 HP. | Check eight labels, sockets, both drag zones and display with actual cables. Prefer fewer exposed controls over unreadable labels. |
| How far does OMN support go? | Explicit profile A. | Compare with actual exported phrases, including rests after changes of duration. Reject uncertain tokens and publish a compatibility table. |
| Should Drift gain sustained cells? | Preserve current semantics initially. | Measure rejected examples and prototype a hold representation separately. Require patch migration tests before adopting a breaking change. |
| Does direct Video routing earn its cost? | Use CV first. | Implement a typed endpoint only for a use case that loses meaningful data through CV and passes take replay. |

## Verification matrix

| Area | Stimulus | Pass condition |
|---|---|---|
| Poly input | 1, 3, 8, 9 and 16 channels, duplicate pitch, shared mono gate, short poly gate, missing VEL, zero VEL, fractional pitch | Match lane identities, velocity defaults and exact release samples. No unintended doubling or quantization. |
| Faults | Remove pitch or gate mid-note, shrink channels, saturate queues, submit nonfinite values, bypass and delete a publisher | No stuck gates, stale module accesses or silent drops. A visible diagnostic identifies the failed path. |
| Editing | Move a group, rename a port, introduce a syntax error, repair and undo it, reload a draft | Last valid revision keeps playing. Preserve unaffected IDs, comments, layout, bindings and raw notes. |
| Timing | Reset on attack, simultaneous release and attack, clock loss, tempo change, repeated seek, changed thread order | Compare event traces using the declared epoch and ordering. Same seed and inputs yield identical traces at a given rate. |
| Routes | One-to-many, two writers, cycle, delayed cycle, duplicate module, reconnect, conflicting transport masters | Only explicitly valid routes run. A renamed publisher stays connected. A duplicate cannot write to the original target. |
| Drift | Captured take, chromatic and scale modes, scene change, lock after preview, long windows, multiple targets | Match expected output voltages and onset samples. Reject unsupported timing and stale edits. Undo restores the previous pattern. |
| Video | Blend+ white over black, sub-frame pulse, repeated frame request, reversed monitor order, resize, pause, skip, reset and bypass | Same effective inputs and history. Identical pixels on the same GPU, driver and format for equivalent routing. Document any cross-device tolerance. |
| Load | Three Scores, two Drifts and Video, then grow until the first limit | Record CPU, memory, callback maxima, p95/p99, late windows, drops, underruns and preview/export rates against baseline. Verify bounded work with no allocation or blocking on the audio thread. |

Run a 30-minute stress pass at 48 kHz with 256-sample buffers and a 1080p24 preview. Include a smaller buffer and a high sample rate. Record CPU, GPU, driver, worker count and exact revision. Require zero stuck gates, missed resets, unintended note loss and audio underruns in the agreed reference workload. Keep deliberately injected overload results separate. Establish performance budgets from P0 measurements.

## Integration and release checklist

- Keep Score in the combined plugin. Confirm model ID and parameter order before saving public fixtures. Reuse shared kit UI, gate handling, undo and module identity. Test native controls in both themes with and without CV.
- Run the existing Drift tests before and after the adapter. Retest ordinary neighbor transport, scene follow, external capture, protected tracks and older project examples. Document any breaking change and update all affected generators and examples together.
- Follow the [Video review checklist](../../video/docs/architecture/SIGNAL-CULT-VIDEO-DEVELOPMENT.md). Keep routing and rendering changes separate. For migrated families include live versus replay tests. If claiming full graph decoupling, require widget-free take export and matching frames for all 20 reference patches.
- Prepare three lessons for the visual manual covering poly capture, Answer in Code and Patch, and Director with Music and Image. Use real Light and Dark captures, synchronized markers, working offline navigation and the shared lab hooks. Run `python tools/local_manuals.py --check` and inspect 390 and 1440 px layouts.
- Follow workspace patch rules for transport, GLUE, GOTO, Inklen palette, stereo routing and separate device-neutral and personal copies. Test actual downloaded files in Rack. Verify stopped startup and beat one with a single RUN.
- Rebuild the combined manifest after module edits and run assembly checks. Test the chosen release revision on Windows x64, Linux x64 and both macOS architectures. Verify licenses, bundled assets and patch dependencies before any release.

## Review record for this proposal

Reviewed the local Drift transport, capture, scale snapping and cell layout, Blend+ opacity and reset inputs, shared guidelines and Video development checklist. The design keeps the existing renderer and take format. No routing, shader, asset, panel, manifest or runtime changes are part of this proposal. No third-party implementation has been imported. No applicable Video recommendation has been waived.

The original design review preceded implementation. The [P3 test record](P3.md) supersedes its verification status. Language examples remain specifications for future tests.
