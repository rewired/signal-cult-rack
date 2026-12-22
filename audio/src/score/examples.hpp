#pragma once
// Starting points for the Studio. Every one reads the keyboard through (latch in ...).
// The written harmony plays until the first key arrives. Reset returns to it.
namespace score {
struct Example {
    const char *name, *hint;
    float knobs[2]; // Starting positions of M1 and M2.
    const char* code;
};
constexpr Example examples[] = {
    {"Body Machine", "126 / root note", {0.1f, 1}, R"((score "Body Machine"
  // EBM sequence. Hold one key to move the whole line. C4 plays it as written.
  (tempo 126)
  (let roots (latch in (omn "w d4 d4 f4 c4")))
  (let riff (omn "s c2 ff stacc marc c2 mf stacc c3 f stacc c2 mf stacc c2 f stacc ds2 stacc c3 stacc c2 mf stacc c2 ff stacc marc c2 mf stacc c3 f stacc as2 stacc c2 mf stacc g2 f stacc as2 stacc c3 stacc"))
  (let Twist (macro 1))
  (let line (key (mutate riff Twist 4) roots))
  (out poly 1 line)
  (out cv 1 (accents line)))
)"},
    {"Voltage Bass", "172 / root note", {0.12f, 0.15f}, R"((score "Voltage Bass"
  // Neurofunk bass. leg slides without a new attack. Rolls grow with Stutter.
  (tempo 172)
  (let roots (latch in (omn "w f4 f4 f4 gs4 w ds4 cs4 f4 c4")))
  (let riff (omn "e. c2 ff marc leg s ds2 leg e c2 stacc -s s c3 f stacc -e s c2 leg cs2 leg e c2 ff marc trem e gs1 leg q c2 ff marc leg e fs2 f leg e f2 leg s ds2 stacc c2 stacc -e e c3 ff trem e as1 leg"))
  (let Twist (macro 1))
  (let Stutter (macro 2))
  (let line (key (stutter (mutate riff Twist 2) Stutter) roots))
  (out poly 1 line)
  (out cv 1 (level (omn "e c4 ff c4 p s c4 f c4 mp e c4 ff c4 mp s c4 f c4 ff e c4 p c4 ff"))))
)"},
    {"Long Horizon", "96 / chord", {1, 1}, R"((score "Long Horizon"
  // Six notes over four accents. Both meet again after three beats, so the pattern drifts
  // across the bar. Hold a chord and the same machine continues in it.
  (tempo 96)
  (section Distance 8)
  (section Closer 8)
  (section Flood 8)
  (let harmony (latch in (omn "w d4f4a4 mp d4f4a4 as3d4f4 as3d4f4 f3a3c4 f3a3c4 c4e4g4 c4e4g4")))
  (let pulse (omn "s c4 ff marc c4 mp stacc c4 stacc c4 stacc"))
  (let figure (omn "s c3 e3 d3 c4 e3 d3"))
  (let clock (arp (weave pulse figure) harmony))
  (let ground (arp (omn "w c2 f leg c2 leg") harmony))
  (let choir (arp (omn "h c4 mp leg h d4 leg w e4 mf leg") harmony))
  (let two (during Distance clock (mix clock ground)))
  (let all (during Flood (mix two choir) two))
  (out poly 1 all)
  (out cv 1 (curve (0 0.15) (8 0.4) (16 0.7) (23 1) (24 0.15))))
)"},
    {"Smoke Room", "82 / chord", {0.15f, 1}, R"((score "Smoke Room"
  // Trip-hop chords behind the beat. Four chord tones, or three with the root on top.
  (tempo 82)
  (swing 60)
  (let harmony (latch in (omn "w d4f4a4c5 d4f4a4c5 as3d4f4a4 a3c4e4g4")))
  (let hand (omn "e. c4d4e4f4 mp leg s d4e4 pp stacc -e e c4d4e4f4 p -s s f4 mf leg e. g4 p s e4 pp stacc h d4e4f4 mp e. g4 p leg s f4 pp stacc -q -e"))
  (let Loose (macro 1))
  (let keys (arp (mutate hand Loose 4) harmony))
  (out poly 1 keys)
  (out cv 1 (level keys)))
)"},
    {"Skyline", "138 / chord", {1, 1}, R"((score "Skyline"
  // Uplifting trance arpeggio. Patch CV to a VCA for the pump on every beat.
  (tempo 138)
  (let harmony (latch in (omn "w a3c4e4 f3a3c4 c4e4g4 g3b3d4")))
  (let accents (omn "s c4 ff c4 mp stacc c4 mf stacc c4 f c4 mp stacc c4 mf stacc c4 ff stacc c4 mp stacc"))
  (let steps (omn "s c4 e4 d4 f4 e4 g4 d4 c4 a4 e4 f4 d4"))
  (let line (arp (weave accents steps) harmony))
  (out poly 1 line)
  (out cv 1 (invert (flash (omn "q c4 ff") 7))))
)"},
    {"Black Chords", "108 / chord", {1, 1}, R"((score "Black Chords"
  // A dark synth-pop answer. The written melody bends to the nearest note of your chord.
  (tempo 108)
  (section Question 4)
  (section Answer 4)
  (let harmony (latch in (omn "w d4f4a4 as3d4f4 g3as3d4 a3cs4e4")))
  (let call (omn "e d4 f stacc d4 mf stacc a4 f stacc f4 mf stacc -e e e4 f leg q f4 e d4 f stacc d4 mf stacc a4 f stacc c5 mf stacc -e e a4 f leg q g4"))
  (let reply (transpose 12 (reverse call)))
  (let line (fit (during Question call reply) harmony))
  (let pad (arp (omn "w c3d3e3 mp") harmony))
  (out poly 1 (mix line pad))
  (out cv 1 (flash line 6)))
)"},
    {"Night Break", "172 / drums", {0.18f, 1}, R"((score "Night Break"
  // Three trigger lanes for kick, snare and hat. Use Split on GATE and VEL.
  // Ghosts are quiet snares. Stutter turns single hits into rolls.
  (tempo 172)
  (let kick (omn "e c2 ff stacc e c2 mf stacc -q -e e c2 ff stacc -q e c2 ff stacc -e -q -s s c2 f stacc e c2 ff stacc -q"))
  (let snare (omn "-q e c3 ff stacc marc -s s c3 pp stacc -s s c3 p stacc -e e c3 ff stacc marc -e -q e c3 ff stacc marc -s s c3 p stacc -s s c3 pp stacc -e e c3 ff stacc marc s c3 p stacc c3 mp stacc"))
  (let hat (omn "e c5 f stacc c5 p stacc c5 mf stacc s c5 p stacc c5 pp stacc"))
  (let Break (macro 1))
  (let cut (stutter snare Break))
  (let drums (mix (mix kick cut) (chance hat 90)))
  (out poly 1 drums)
  (out cv 1 (invert (flash kick 6))))
)"},
    {"Broken Toy", "94 / drums", {0.2f, 1}, R"((score "Broken Toy"
  // A crooked break. The hats run in five against the beat, so the groove never sits still.
  (tempo 94)
  (swing 64)
  (let kick (omn "e c2 ff stacc -s s c2 mf stacc -q -s s c2 ff stacc e c2 mf stacc -q"))
  (let snare (omn "-q e c3 ff stacc marc -s s c3 p stacc -q s c3 ff stacc marc c3 pp stacc -s s c3 mp stacc"))
  (let hat (omn "s c5 f stacc c5 pp stacc e c5 mf stacc s c5 p trem"))
  (let Break (macro 1))
  (let drums (mix (stutter (mix kick snare) Break) (stutter hat Break)))
  (out poly 1 drums)
  (out cv 1 (accents snare)))
)"},
};
} // namespace score
