# Particles handover for Strange Pact integration

[Signal Cult for VCV Rack](https://docs.signal-cult.works/) · [Engine and build notes](README.md) · [Ringfall guide](examples/Ringfall.md)

## Scope and baseline

This is the Particles side of a two-branch handover. Obtain the independent Strange Pact handover before integrating. No integration, publication or installation is authorized by this document. Keep both feature worktrees intact.

| Reference | Snapshot |
| --- | --- |
| Worktree | `worktrees/feature-particles` on `feature/particles` |
| Base | `4d5f6f4d27ca09195a558aa97ef23e43a5cd99fb` |
| Engines, Rack adapters, panels and manual | `64722720775e00c10f2ec6b5cb43ee9d166bf1b5` |
| Ringfall and last implementation commit | `0827db7bccde0c7677f263447c50311792095aad` |
| Observed Strange Pact tip | `feature/rift` at `b175b5c7fccdf6a093aa9f06373eca0829153c6f` |
| Common ancestor of both features | `3fd38b187bb895771de50911c2fd59099d65ecf9` |
| Observed main | `94b3141533cb2b970aa1aa502c681673e146a207` |

Recheck these refs and local changes in the new session. Main advanced beyond the Particles base. Preserve newer work including panel locking. At handover, main, Particles and Strange Pact all say SignalCult 2.2.2 but have 82, 86 and 83 models respectively. The active local manifest had 82 when rechecked. An earlier installation of the Particles build was verified at the time. Check actual model slugs before opening demos. The expected union is 87 only if the baseline stays unchanged.

## Creative direction for the next chat

The starting point was the sparse clicks, cuts and gaps of Vottur. The broader idea is a playable audiovisual instrument. A changing picture can supply a score. A click marks an edge, a short tone traces its height, fading copies reveal its history and a cut exposes silence. Let the player hear and see which event caused a change. Leave space between events. Keep each of the four modules useful on its own.

The original signal-flow sketch explored this loop. It is a design reference, separate from the working Ringfall patch.

```text
Reaction Diffusion (evolving picture)
    -> Imprint (edges to triggers, height to pitch)
    -> Dust (clicks and short sine tones)
    -> Decay (progressively quieter, worn copies)
    -> Corrupt (gaps and repeats) -> stereo out
           |
           +-> optional audio copy -> Luma Drive -> grayscale for the next picture
```

First listen with the return disconnected. Then compare the same passage with a small amount of audio affecting the next image. Can a sound change the picture enough to cause a new sound? Verify the actual image input, frame delay and gain control before closing this loop. The diagram does not establish that the video graph supports a direct cycle. Ringfall uses Pattern and has no such return.

Strange Pact offers another way to generate the score. Compare scanning the visible image with using collision, escape and recall events directly. Try each separately before combining them. In Residual Memory below, the question is whether recalling a visual state can also bring back an audible trace. Freezing the current Decay buffer alone cannot retrieve an earlier buffer associated with a particular picture. Decide whether the desired relationship is a shared gesture or actual paired memories.

### Selective variation across the system

The seed sketch explored keeping a piece recognizable while changing one aspect at a time. These are six independently lockable musical decisions and their proposed owners. They are separate from physical panel locks.

| Domain | Proposed owner | What the player can hold steady |
| --- | --- | --- |
| Rhythm | Drift | Onsets and rests |
| Harmony | Drift | Pitch choices |
| Structure | Score | Order and duration of sections |
| Timbre | Dust | Character of individual sounds |
| Motion | Modulation | Movement over time |
| Image | Visual source | Visual pattern |

The sketch starts with only **Timbre** unlocked. **Vary** changes a small part of each unlocked lane. **Reroll** replaces those lanes completely. **Back** restores the preceding variation. With everything locked, both generation actions are disabled. The sketch keeps ten states and uses illustrative random values. It does not implement a reproducible seed protocol.

For a first listening test, hold the picture, timing, notes, sections and movement fixed. Vary Dust, undo, then reroll only Dust. Repeat with only the image unlocked. Distinguish a fixed seed from a fixed result. If Imprint drives Dust, a new picture can change the onset pattern even with Drift locked. For a strict rhythm comparison, keep the trigger source independent of the picture and use image CV for timbre. Leave feedback off during this comparison.

Open design questions include where seeds and history live, when a variation takes effect, how reset and saved patches reproduce a performance, and whether Strange Pact recall should restore any of these choices. Test independent repeatable streams in the portable core before committing to a Rack controller or a DAW interface. Keep host-specific wiring outside that core.

## Boundaries to preserve

- Keep the C++17 core in [engine.hpp](engine.hpp) and shared parameter metadata in [controls.hpp](controls.hpp) independent of Rack, OpenGL, VST3 and CLAP. One state per processor, normalized controls, seconds per sample, octaves relative to middle C. Only the Rack adapter exists. A shared six-seed system for Drift and Score remains a concept.
- [Rack adapter](../video/src/particles.hpp) owns CV conversion, gates, samples from the video graph, live displays and rendering. All four models use 18 HP, parameters 0–7 for base, 8–15 for signed Influence and 16–17 for selectors. Keep native port IDs stable. [rack.json](rack.json) feeds the combined manifest through assemble.py. All four register in video/src/plugin.cpp under SC_COMBINED, including the three Audio models.
- Imprint reads a 128 × 32 luminance image via LatestFrame. The live reader needs a graphics context. Corrupt uses an audio event to blank the picture in every mode when Mix is above zero. Blank frames do not carry the audio slice operation into the video domain. The detached evaluator exists, but live versus take equivalence and short-event capture are unverified.

## Patch contract

All IDs below are zero-based and local to each port direction. Control CV inputs follow the primary inputs in panel order. A cable needs nonzero signed Influence to modulate a base value.

| Model | Primary inputs | Outputs |
| --- | --- | --- |
| Imprint | 0 IMAGE, 1 SYNC | 0 TRIG, 1 V/OCT, 2 VEL, 3 PAN, 4 DENS, 5 AUDIO |
| Dust | 0 TRIG, 1 V/OCT, 2 VEL, 3 RST | 0 CLICK, 1 PIP, 2 L, 3 R |
| Decay | 0 L, 1 R, 2 FREEZE, 3 RST | 0 WET L, 1 WET R, 2 L, 3 R |
| Corrupt | 0 L, 1 R, 2 IMAGE, 3 CLK | 0 IMAGE, 1 EVENT, 2 L, 3 R |

Use [Ringfall](examples/Ringfall.vcv) as the working reference. It runs at 96 BPM. Clean Pattern feeds Imprint and Corrupt separately. Imprint triggers and pitches Dust, then stereo flows through Decay, Corrupt and the transport mute. The picture after Corrupt goes to Monitor. RUN and RST both restart scanning, the voice, memory and sweep. Corrupt has no reset input and its random state continues. [demo.py](demo.py) generates separate portable and personal files under build/demo. Preserve personal edits.

## Proposed first experiment — Residual Memory

This is a new patch idea. Preserve Ringfall and Red Thread. Confirm all Strange Pact output IDs, voltages and pulse durations from the other handover and the actual source. The saved Rack model ID is StrangePact.

1. Split the clean Strange Pact IMAGE to Imprint and Corrupt. Feed Corrupt IMAGE to Monitor. Begin without video feedback. Keep the two stereo paths separate until levels are checked.
2. Try COLLIDE into Dust TRIG, PITCH A into V/OCT and Imprint PAN into Dust Matter CV. Set Entropy and Gravity to zero for direct pitch tracking. A connected TRIG replaces Dust's internal scheduler, so Density and Order have no effect in this configuration. For a second variation, unplug TRIG and use DENS to modulate Density.
3. Try ESCAPE at Corrupt CLK with Chance at 100% for the first check. The external clock replaces the internal timer. Lower Chance after verifying contact and departure by ear and eye.
4. Try AGE into Decay Wear and a recall event into FREEZE. Freeze needs a sustained gate. Stretch short recall pulses or use a timed envelope. Never join two outputs directly. If memories should decay during the hold, note that Freeze suspends writing.
5. Link transport and reset, then check silence, first beat, stereo, monitor and optional feedback separately. Follow the workspace patch checklist for palette, GLUE, GOTO, both device variants and actual Rack reloads.

## Merge and verification

Start from the reviewed main commit in a new branch and matching worktree, for example `integration/strange-pact-particles` and `worktrees/integration-strange-pact-particles`. Compare both feature deltas first. Both touched video/src/plugin.cpp, video/src/replay_evaluators.hpp, video/src/style.hpp, tools/local_manuals.py, plugin.json and shared/index.html. Preserve both evaluator factories, the Audio footer and both manual build paths. Regenerate the manifest and landing page from sources. Recheck registration order and slug uniqueness.

Run the [standalone and Rack tests](README.md), initialize pinned Link/Asio dependencies, run `python assemble.py manifest`, `python assemble.py check`, build the combined plugin and verify the actual archive with verify.py. Run `python tools/local_manuals.py --check` and the full Particles guide check. Test both original demos in isolated Rack profiles before making the joint patch. Never substitute either single-feature package for the combined build.

Prior checks covered Windows x64, Rack 2.6.6, both themes, 44.1/48/96 kHz standalone tests, 152 marker checks per guide configuration and both Ringfall variants with 17 modules, 35 cables, 13 labels and seven jumps. The local Particles-only archive SHA-256 was `543128e6d4863d16fd74a3804feb92ca68800ef313cbfe217c7f298c2dc9fde5`. It predates the Ringfall commit. No cross-platform build, manual drag audit, full take replay comparison, joint patch or release was completed here.
