#pragma once
// Drift and Score share identical pattern order, names and seeded choices.
namespace scarp {
inline int wrap(int a, int n) {
    return (a % n + n) % n;
}
// lowbias32 mixer, Chris Wellons (hash-prospector, Unlicense).
inline unsigned mix(unsigned x) {
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    return x ^ (x >> 16);
}
inline constexpr const char* arpNames[] = {
    "Up",    "Down",    "Pendulum",   "Bounce",     "Random", "Low pedal", "High pedal",   "Alberti",
    "Climb", "Descend", "Outside in", "Inside out", "Pairs",  "Skip",      "Mirror steps", "Orbit"};
inline int arpIndex(int mode, int j, int n, unsigned seed) {
    if (n < 2)
        return 0;
    if (j < 0)
        j = wrap(j, n * (n - 1) * 12);
    int i = j % n, turn = j % (2 * n - 2), pedal = 1 + (j / 2) % (n - 1);
    switch (mode) {
    case 1:
        return n - 1 - i;
    case 2:
        return turn < n ? turn : 2 * n - 2 - turn;
    case 3:
        return j / n % 2 ? n - 1 - i : i;
    case 4:
        return mix(seed * 733u + j) % n;
    case 5:
        return j % 2 ? pedal : 0;
    case 6:
        return j % 2 ? n - 1 - pedal : n - 1;
    case 7:
        return j % 4 == 0 ? 0 : j % 4 == 2 ? n / 2 : n - 1;
    case 8:
        return (j / 3 + j % 3) % n;
    case 9:
        return n - 1 - (j / 3 + j % 3) % n;
    case 10:
        return i % 2 ? n - 1 - i / 2 : i / 2;
    case 11:
        return wrap((n - 1) / 2 + (i % 2 ? (i + 1) / 2 : -i / 2), n);
    case 12:
        return (j / 2 + 2 * (j % 2)) % n;
    case 13:
        return (i * 2 + (n % 2 ? 0 : i / (n / 2))) % n;
    case 14:
        return wrap(j / 4 + (j % 4 == 1 ? 2 : j % 4 == 3 ? -1 : 0), n);
    case 15:
        return wrap((j / 3) + (j % 3 == 1 ? n / 2 : j % 3 == 2 ? -1 : 0), n);
    default:
        return i;
    }
}
} // namespace scarp
