// BeatWarpPresets.h
// Time-remapping envelopes, Gross-Beat style.
//
// Every preset maps a phase x in [0,1) inside one rhythmic cycle to:
//   pos  - where to read inside the cycle (0..1, can go slightly outside)
//   gate - brightness/opacity multiplier (0 = black/transparent, 1 = full)
// A straight line pos = x means "play normally".

#pragma once
#include <cmath>
#include <algorithm>

namespace BeatWarp {

static const int kNumPresets = 8;

static const char* const kPresetNames[kNumPresets] = {
    "1. Stutter Chop",
    "2. Slowed 0.5x",
    "3. Tape Stop",
    "4. Reverse Rewind",
    "5. Glitch Shuffle",
    "6. Trance Gate",
    "7. DJ Scratch",
    "8. Boomerang 2x",
};

static const char* const kPresetHints[kNumPresets] = {
    "Repeats short slices: 1/8 stutters, then rapid 1/16 repeats on the last beat.",
    "Plays the first half of each cycle at half speed (slowed), then jumps ahead.",
    "Normal for half the cycle, then slows down to a full stop and fades out.",
    "Plays forward for half the cycle, then rewinds back to the start in reverse.",
    "Shuffled 1/16 slices with freezes, reverses, double-speed bits and gaps.",
    "Normal playback with a rhythmic on/off gate (flashes to black).",
    "Back-and-forth wobble on every beat, like a DJ scratching a record.",
    "Plays the cycle at double speed, then plays it backwards at double speed.",
};

struct Sample {
    double pos;
    double gate;
};

static const double kPi = 3.14159265358979323846;

// One step of a 16-step pattern: reading starts at `start` (in steps) and
// advances `rate` steps per step (1 = normal, 0 = freeze, -1 = reverse).
struct Step {
    double start;
    double rate;
    double gate;
};

static inline Sample evalSteps(const Step* steps, int n, double x, double smooth)
{
    double sx = x * n;
    int s = std::min(std::max(int(std::floor(sx)), 0), n - 1);
    double u = sx - s;
    Sample r;
    r.pos = (steps[s].start + steps[s].rate * u) / n;
    // Gate with a short linear ramp at the start of a step whenever the
    // gate value changes, so the flashes don't look harsh.
    double g = steps[s].gate;
    double gPrev = steps[(s + n - 1) % n].gate;
    if (smooth > 0.0 && g != gPrev) {
        // ramp centred on the step boundary so frames landing exactly on the
        // boundary already switch half-way (no one-frame lag at low fps)
        double k = std::min(1.0, (u + 0.5 * smooth) / smooth);
        g = gPrev + (g - gPrev) * k;
    }
    r.gate = g;
    return r;
}

// smooth: gate ramp length as a fraction of one 1/16 step (0..1)
static inline Sample evalPreset(int preset, double x, double smooth)
{
    x = x - std::floor(x); // keep in [0,1)
    Sample r = { x, 1.0 };

    switch (preset) {
    case 0: { // Stutter Chop
        static const Step st[16] = {
            {0, 1, 1}, {1, 1, 1}, {0, 1, 1}, {1, 1, 1},
            {4, 1, 1}, {5, 1, 1}, {4, 1, 1}, {5, 1, 1},
            {8, 1, 1}, {9, 1, 1}, {8, 1, 1}, {9, 1, 1},
            {12, 1, 1}, {12, 1, 1}, {12, 1, 1}, {12, 1, 1},
        };
        r = evalSteps(st, 16, x, smooth);
        break;
    }
    case 1: { // Slowed 0.5x
        r.pos = x * 0.5;
        break;
    }
    case 2: { // Tape Stop
        if (x < 0.5) {
            r.pos = x;
        } else {
            double y = (x - 0.5) / 0.5;              // 0..1
            r.pos = 0.5 + 0.5 * (y - 0.5 * y * y);   // speed goes 1 -> 0
            if (y > 0.8)
                r.gate = std::max(0.0, 1.0 - (y - 0.8) / 0.2);
        }
        break;
    }
    case 3: { // Reverse Rewind
        r.pos = (x < 0.5) ? x : (1.0 - x);
        break;
    }
    case 4: { // Glitch Shuffle
        static const Step st[16] = {
            {0, 1, 1},  {1, 1, 1},  {3, -1, 1}, {3, 1, 1},
            {4, 0, 1},  {4, 1, 0},  {4, 1, 1},  {4, 2, 1},
            {8, 1, 1},  {9, 1, 1},  {8, 1, 1},  {11, -1, 0},
            {12, 0.5, 1}, {12.5, 0.5, 1}, {14, 1, 1}, {14, 1, 0},
        };
        r = evalSteps(st, 16, x, smooth);
        break;
    }
    case 5: { // Trance Gate
        static const Step st[16] = {
            {0, 1, 1},  {1, 1, 0},  {2, 1, 1},  {3, 1, 1},
            {4, 1, 0},  {5, 1, 1},  {6, 1, 1},  {7, 1, 0},
            {8, 1, 1},  {9, 1, 0},  {10, 1, 1}, {11, 1, 1},
            {12, 1, 0}, {13, 1, 1}, {14, 1, 0}, {15, 1, 1},
        };
        r = evalSteps(st, 16, x, smooth);
        break;
    }
    case 6: { // DJ Scratch: speed swings between +3.5x and -1.5x, 4x per cycle
        const double A = 2.5 / (8.0 * kPi);
        r.pos = x - A * std::sin(8.0 * kPi * x);
        break;
    }
    case 7: { // Boomerang 2x
        r.pos = (x < 0.5) ? (2.0 * x) : (2.0 - 2.0 * x);
        break;
    }
    default:
        break;
    }
    return r;
}

} // namespace BeatWarp
