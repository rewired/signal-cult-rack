#pragma once

// Playback tests need a running generator. New modules start with an empty grid.
struct PlayingDrift : Drift {
    PlayingDrift() {
        put(Run, 1);
        for (int t = 0; t < 8; ++t)
            put(trackParamId(t, Chance), 78);
    }
};
