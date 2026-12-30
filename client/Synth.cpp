#include "Synth.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <tuple>

namespace synth {
namespace {
constexpr float kTau = 6.2831853f, kSr = static_cast<float>(kRate);

thread_local uint32_t gTake = 0;                                    // which take of a sound is being made
float vary(float spread) { return gTake == 1 ? 1 - spread : gTake == 2 ? 1 + spread : 1; }  // the first is the plain one

struct Noise {
    uint32_t s;
    explicit Noise(uint32_t seed) : s((seed + gTake * 1009) * 2654435761u | 1) {}
    float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return static_cast<float>(static_cast<int32_t>(s)) / 2147483648.0f; }
    float unit() { return ((*this)() + 1) / 2; }
};

// State variable filter: low, band and high outputs, stable while its frequency moves.
struct Filter {
    float a = 0, b = 0, low = 0, band = 0, high = 0;
    void run(float x, float hz, float q = 0.7f) {
        const float g = std::tan(kTau / 2 * std::min(hz, kSr * 0.45f) / kSr), k = 1 / q, d = 1 / (1 + g * (g + k));
        high = (x - (g + k) * a - b) * d;
        band = g * high + a;
        a = g * high + band;
        low = g * band + b;
        b = g * band + low;
    }
    float lp(float x, float hz, float q = 0.7f) { run(x, hz, q); return low; }
    float bp(float x, float hz, float q = 0.7f) { run(x, hz, q); return band / q; }
    float hp(float x, float hz, float q = 0.7f) { run(x, hz, q); return high; }
};

size_t frames(float seconds) { return static_cast<size_t>(seconds * kSr); }
float decay(float t, float tau) { return t < 0 ? 0 : std::exp(-t / tau); }
float slide(float from, float to, float t, float tau) { return to + (from - to) * std::exp(-t / tau); }
float drive(float x) { return std::tanh(x); }

void normalise(Wave& w, float peak) {
    float top = 1e-6f;
    for (float x : w) top = std::max(top, std::fabs(x));
    for (float& x : w) x *= peak / top;
}
void fadeEnds(Wave& w, float seconds) {
    const size_t n = std::min(frames(seconds), w.size());
    for (size_t i = 0; i < n; ++i) w[w.size() - 1 - i] *= static_cast<float>(i) / static_cast<float>(n);
}
// Small speakers cannot play deep bass, so the punch has to sit higher: turns down what is below the crossover.
void lean(Wave& w, float hzLimit, float keep, size_t channels = 1) {
    for (size_t c = 0; c < channels; ++c) {
        Filter f, g;
        for (size_t i = c; i < w.size(); i += channels) { const float x = w[i]; w[i] = x * keep + g.hp(f.hp(x, hzLimit), hzLimit) * (1 - keep); }
    }
}
void mix(Wave& to, const Wave& what, float at, float gain) {
    const size_t start = frames(at);
    for (size_t i = 0; i < what.size() && start + i < to.size(); ++i) to[start + i] += what[i] * gain;
}

// One round leaving a barrel: the crack, the pressure thump and the air answering from the hills.
Wave shot(uint32_t seed, float seconds, float crack, float crackTau, float bodyHz, float bodyTau, float subFrom, float subTo, float subTau, float tail, float tailHz, float tailTau) {
    Wave w(frames(seconds));
    Noise n(seed);
    Filter c, b, r;
    float phase = 0;
    bodyHz *= vary(0.13f); tailHz *= vary(-0.18f); tailTau *= vary(0.2f); crack *= vary(-0.15f);
    for (size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / kSr;
        phase += slide(subFrom, subTo, t, subTau * 0.5f) / kSr;
        const float x = n();
        float v = c.hp(x, 1400) * crack * decay(t, crackTau) + b.lp(x, slide(bodyHz * 3, bodyHz, t, 0.02f)) * 2.2f * decay(t, bodyTau) + std::sin(kTau * phase) * 1.3f * decay(t, subTau);
        const float air = std::min(1.0f, t / 0.03f) * decay(t, tailTau) * (0.75f + 0.25f * std::sin(kTau * 3.1f * t));
        v = drive(v * 1.6f) + r.lp(x, slide(tailHz * 2, tailHz * 0.5f, t, tailTau)) * tail * air;
        w[i] = v;
    }
    fadeEnds(w, 0.05f);
    return w;
}

Wave explosion(uint32_t seed, float seconds, float size) {
    Wave w(frames(seconds));
    Noise n(seed);
    Filter a, b, g, h;
    float phase = 0, grain = 0;
    size *= vary(0.11f);
    for (size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / kSr;
        phase += slide(95 / size, 30 / size, t, 0.09f * size) / kSr;
        const float x = n();
        const float fire = a.lp(x, slide(3800, 170 / size, t, 0.13f * size)) * 2.6f * decay(t, 0.28f * size);
        const float roll = b.lp(x, 210 / size) * 3.4f * std::min(1.0f, t / 0.08f) * decay(t, 0.5f * size) * (0.7f + 0.3f * std::sin(kTau * 5.3f * t + 2 * std::sin(kTau * 1.7f * t)));
        const float sub = std::sin(kTau * phase) * 1.5f * decay(t, 0.22f * size);
        // Falling debris: sparse grains, thinning out.
        if (n.unit() < 22.0f / kSr * decay(t - 0.15f, 0.5f * size)) grain = 0.25f + 0.75f * n.unit();
        grain *= 0.9965f;
        const float debris = (g.bp(x, 2300, 2.5f) + 0.6f * h.bp(x, 900, 3)) * grain * 0.5f;
        w[i] = drive((h.hp(x, 1800) * decay(t, 0.012f) * 1.4f + fire + roll + sub) * 1.15f) + debris;
    }
    fadeEnds(w, 0.15f);
    return w;
}

// Struck metal: partials that do not form a chord.
Wave clank(float hz, float seconds, float tau) {
    Wave w(frames(seconds));
    constexpr float ratio[] = {1, 1.83f, 2.71f, 4.18f, 5.93f, 7.6f};
    for (size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / kSr;
        for (int k = 0; k < 6; ++k) w[i] += std::sin(kTau * hz * ratio[k] * t) * decay(t, tau / (1 + 0.6f * static_cast<float>(k))) / (1 + 0.5f * static_cast<float>(k));
    }
    return w;
}
Wave bell(float hz, float seconds, float tau) {
    Wave w(frames(seconds));
    for (size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / kSr;
        w[i] = std::sin(kTau * hz * t + 1.6f * decay(t, tau * 0.4f) * std::sin(kTau * hz * 2.005f * t)) * decay(t, tau) * std::min(1.0f, t / 0.004f);
    }
    fadeEnds(w, 0.02f);
    return w;
}
Wave blip(float from, float to, float seconds) {
    Wave w(frames(seconds));
    float phase = 0;
    for (size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / kSr, k = t / seconds;
        phase += (from + (to - from) * k) / kSr;
        w[i] = (std::sin(kTau * phase) + 0.25f * std::sin(2 * kTau * phase)) * std::sin(kTau / 2 * std::min(1.0f, k * 1.02f)) ;
    }
    return w;
}
Wave squelch(uint32_t seed, float seconds) {  // the breath of a radio channel opening
    Wave w(frames(seconds));
    Noise n(seed);
    Filter f;
    for (size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / kSr;
        w[i] = f.bp(n(), 1900, 1.4f) * std::min(1.0f, t / 0.004f) * decay(t, seconds * 0.45f);
    }
    fadeEnds(w, 0.01f);
    return w;
}

// Somebody talks over a bad radio: a throat, vowels, stops, and the narrow band of a field set. The sounds of speech
// without words, so that it fits both languages. Rise: how the voice ends, up or down.
Wave voice(uint32_t seed, int syllables, float pitch, float rise, float pace = 0.125f) {
    constexpr float vowels[][3] = {{730, 1190, 2440}, {390, 1990, 2550}, {300, 870, 2240}, {530, 1840, 2480}, {570, 840, 2410}, {660, 1720, 2410}};
    Wave w(frames(pace * static_cast<float>(syllables) + 0.12f));
    Noise n(seed);
    Filter f1, f2, f3, hiss, low, high;
    std::vector<int> v;
    std::vector<float> stress;
    for (int i = 0; i <= syllables; ++i) { v.push_back(static_cast<int>(n.unit() * 5.99f)); stress.push_back(0.65f + 0.35f * n.unit()); }
    float phase = 0, jitter = 0;
    for (size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / kSr, at = std::min(t / pace, static_cast<float>(syllables) - 0.001f), u = at - std::floor(at), all = at / static_cast<float>(syllables), x = n();
        const size_t k = static_cast<size_t>(at);
        jitter += (x - jitter) * 0.002f;
        phase += pitch * (1 + 0.10f * std::sin(kTau * all * 1.3f) + rise * all * all + 0.6f * jitter + 0.05f * stress[k]) / kSr;
        phase -= std::floor(phase);
        const float throat = (phase < 0.6f ? phase / 0.6f : (1 - phase) / 0.4f) * 2 - 1 + 0.12f * x, glide = std::clamp((u - 0.55f) / 0.45f, 0.0f, 1.0f);
        const auto tone = [&](int m) { return vowels[v[k]][m] + (vowels[v[k + 1]][m] - vowels[v[k]][m]) * glide; };
        const float open = std::min(1.0f, u / 0.14f) * std::min(1.0f, (1 - u) / 0.2f) * stress[k] * (t < pace * static_cast<float>(syllables) ? 1.0f : 0.0f), stop = u < 0.16f ? std::exp(-u * 30) : 0;
        const float said = (f1.bp(throat, tone(0), 6) + 0.7f * f2.bp(throat, tone(1), 9) + 0.35f * f3.bp(throat, tone(2), 10)) * open * 4 + hiss.bp(x, 2300 + 900 * stress[k], 1.5f) * stop * 0.16f;
        w[i] = drive(low.lp(high.hp(said, 420), 2700) * 2.4f) + x * 0.018f;
    }
    fadeEnds(w, 0.02f);
    return w;
}
Wave onAir(uint32_t seed, int syllables, float pitch, float rise, float peak) {  // with the click and the breath of the channel around it
    const float pace = 0.118f * vary(0.07f), said = pace * static_cast<float>(syllables) + 0.12f;
    Wave w(frames(said + 0.3f));
    mix(w, squelch(seed + 1, 0.07f), 0, 0.45f);
    mix(w, voice(seed + gTake * 31, syllables, pitch * vary(0.12f), rise, pace), 0.06f, 0.9f);
    mix(w, squelch(seed + 2, 0.13f), said + 0.05f, 0.4f);
    normalise(w, peak);
    return w;
}
// Boots, straps, a rifle taken up; the same grains with other tones make tools and gravel.
Wave rattle(uint32_t seed, float seconds, int knocks, float tone, float tau) {
    Wave w(frames(seconds));
    Noise n(seed);
    for (int i = 0; i < knocks; ++i) {
        Filter f;
        const float at = seconds * 0.8f * (static_cast<float>(i) + 0.4f * n.unit()) / static_cast<float>(knocks), hertz = tone * (0.75f + 0.5f * n.unit()), loud = 0.6f + 0.4f * n.unit();
        Wave k(frames(tau * 6));
        for (size_t j = 0; j < k.size(); ++j) k[j] = f.bp(n(), hertz, 2.2f) * decay(static_cast<float>(j) / kSr, tau) * loud;
        mix(w, k, at, 1);
    }
    return w;
}
// An engine is given throttle: firing pulses whose rate climbs and falls back.
Wave rev(uint32_t seed, float seconds, float from, float to, float bite) {
    Wave w(frames(seconds));
    Noise n(seed);
    Filter a, b;
    float phase = 0;
    for (size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / kSr, u = t / seconds, push = std::sin(kTau / 2 * std::pow(u, 0.7f)), x = n();
        phase += (from + (to - from) * push) / kSr;
        phase -= std::floor(phase);
        const float fire = std::exp(-phase * 6) - 0.16f;
        w[i] = drive((a.lp(fire, 380 + 900 * push) * 2.2f + b.bp(x * std::max(0.0f, fire), 1300, 0.8f) * bite) * (0.55f + 0.6f * push)) * std::min(1.0f, t / 0.03f);
    }
    fadeEnds(w, seconds * 0.35f);
    return w;
}
Wave whine(uint32_t seed, float seconds, float from, float to, float air) {  // a turbine spooling up
    Wave w(frames(seconds));
    Noise n(seed);
    Filter f, g;
    float phase = 0;
    for (size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / kSr, u = t / seconds, tone = from + (to - from) * std::min(1.0f, u * 1.4f), env = std::min(1.0f, t / 0.08f) * std::min(1.0f, (1 - u) / 0.45f);
        phase += tone / kSr;
        w[i] = ((std::sin(kTau * phase) + 0.4f * std::sin(kTau * phase * 2.51f)) * 0.28f + f.bp(n(), tone * 0.9f, 2) * air + g.lp(n(), 420) * air) * env;
    }
    return w;
}

// ---------------------------------------------------------------- instruments

using Table = std::array<float, 2049>;
Table harmonics(int count, float slope, float evens) {
    Table t{};
    for (int k = 1; k <= count; ++k)
        for (int i = 0; i <= 2048; ++i) t[static_cast<size_t>(i)] += std::sin(kTau * static_cast<float>(k * i) / 2048) * std::pow(static_cast<float>(k), -slope) * (k % 2 ? 1 : evens);
    float top = 0;
    for (float x : t) top = std::max(top, std::fabs(x));
    for (float& x : t) x /= top;
    return t;
}
float hz(float semitones) { return 146.832f * std::exp2(semitones / 12); }  // from D3

// A stereo canvas whose end runs into its beginning.
struct Score {
    Wave w;
    size_t n;
    explicit Score(float seconds) : w(frames(seconds) * 2), n(frames(seconds)) {}
    void add(size_t frame, float left, float right) { const size_t i = frame % n * 2; w[i] += left; w[i + 1] += right; }
    void add(const Wave& mono, float at, float gain, float pan) {
        const size_t s = frames(at);
        for (size_t i = 0; i < mono.size(); ++i) add(s + i, mono[i] * gain * (1 - pan), mono[i] * gain * pan);
    }
    void note(const Table& t, float at, float seconds, float f, float gain, float pan, float attack, float release, float vibrato = 0, float swell = 0) {
        const size_t s = frames(at), len = frames(seconds + release);
        float phase = 0;
        for (size_t i = 0; i < len; ++i) {
            const float x = static_cast<float>(i) / kSr;
            float env = std::min(1.0f, x / attack) * (x > seconds ? std::max(0.0f, 1 - (x - seconds) / release) : 1);
            env *= env * (3 - 2 * env) * (1 - swell + swell * std::min(1.0f, x / seconds));
            phase += f * (1 + vibrato * std::min(1.0f, x / 0.6f) * std::sin(kTau * 5.2f * x)) / kSr;
            phase -= std::floor(phase);
            const float p = phase * 2048;
            const size_t k = static_cast<size_t>(p);
            const float v = (t[k] + (t[k + 1] - t[k]) * (p - static_cast<float>(k))) * env * gain;
            add(s + i, v * (1 - pan), v * pan);
        }
    }
    // Room around everything; the loop is run through twice so that its tail is already there at the start.
    void reverb(float amount) {
        constexpr int comb[] = {1557, 1617, 1491, 1422, 1277, 1356}, pass[] = {225, 556, 441};
        Wave wet(w.size());
        for (size_t side = 0; side < 2; ++side) {
            std::vector<Wave> c, p;
            for (int d : comb) c.emplace_back(static_cast<size_t>(d) + side * 23);
            for (int d : pass) p.emplace_back(static_cast<size_t>(d) + side * 23);
            float damp[6] = {};
            for (size_t i = 0; i < 2 * n; ++i) {
                const float in = (w[i % n * 2] + w[i % n * 2 + 1]) * 0.5f;
                float out = 0;
                for (size_t k = 0; k < c.size(); ++k) {
                    float& cell = c[k][i % c[k].size()];
                    out += cell;
                    damp[k] = cell * 0.65f + damp[k] * 0.35f;
                    cell = in + damp[k] * 0.84f;
                }
                for (Wave& q : p) { float& cell = q[i % q.size()]; const float y = cell - out * 0.5f; cell = out + cell * 0.5f; out = y; }
                if (i >= n) wet[(i - n) * 2 + side] = out;
            }
        }
        for (size_t i = 0; i < w.size(); ++i) w[i] += wet[i] * amount * 0.16f;
    }
};

// A plucked string (Karplus and Strong): the voice of an oud, two strings to a course.
Wave pluck(float f, float seconds, uint32_t seed) {
    Wave w(frames(seconds));
    for (int string = 0; string < 2; ++string) {
        Noise n(seed + static_cast<uint32_t>(string) * 77);
        const float period = kSr / (f * (string ? 1.0025f : 1)) - 0.5f;
        const size_t whole = static_cast<size_t>(period);
        const float part = period - static_cast<float>(whole);
        Wave line(whole + 2);
        Filter soft;
        for (float& x : line) x = soft.lp(n(), 3200);
        float last = 0;
        for (size_t i = 0; i < w.size(); ++i) {
            const size_t a = i % line.size();
            const float now = line[(a + line.size() - whole) % line.size()], old = line[(a + line.size() - whole - 1) % line.size()];
            const float x = now * (1 - part) + old * part;
            line[a] = 0.9965f * 0.5f * (x + last);
            last = x;
            w[i] += x * 0.5f;
        }
    }
    Filter body;
    for (float& x : w) x = x * 0.75f + body.bp(x, 210, 1.2f) * 0.7f;  // the hollow of the wooden bowl
    fadeEnds(w, 0.1f);
    return w;
}
Wave drum(float from, float to, float tau, float skin, uint32_t seed) {
    Wave w(frames(tau * 7));
    Noise n(seed);
    Filter f;
    float phase = 0;
    for (size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / kSr;
        phase += slide(from, to, t, tau * 0.25f) / kSr;
        w[i] = std::sin(kTau * phase) * decay(t, tau) + f.bp(n(), 900, 0.8f) * skin * decay(t, 0.02f);
    }
    return w;
}
Wave tak(uint32_t seed, float tone, float tau) {
    Wave w(frames(tau * 7));
    Noise n(seed);
    Filter f, g;
    for (size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / kSr, x = n();
        w[i] = (f.bp(x, tone, 2) + 0.5f * g.hp(x, 4500)) * decay(t, tau) + 0.3f * std::sin(kTau * tone * 0.42f * t) * decay(t, tau * 0.7f);
    }
    return w;
}

struct Note { float beat, tone, beats; };

// Horns: three slightly different players.
void horns(Score& s, const Table& t, float at, float seconds, float tone, float gain) {
    for (int k = 0; k < 3; ++k) s.note(t, at + 0.012f * static_cast<float>(k), seconds, hz(tone) * (1 + 0.0022f * static_cast<float>(k - 1)), gain / 3, 0.35f + 0.15f * static_cast<float>(k), 0.07f, 0.18f, 0.0025f, 0.35f);
}
}  // namespace

Wave cue(Cue c, int take) {
    gTake = static_cast<uint32_t>(take);
    const auto parts = [](float seconds, float peak, std::initializer_list<std::tuple<Wave, float, float>> list) {  // sound, when, how loud
        Wave w(frames(seconds));
        for (const auto& [what, at, gain] : list) { Wave one = what; normalise(one, 1); mix(w, one, at, gain); }
        fadeEnds(w, 0.03f);
        normalise(w, peak);
        return w;
    };
    switch (c) {
    case Cue::Rifle: {  // a squad's short burst
        Wave w(frames(0.75f));
        for (int i = 0; i < 4; ++i) mix(w, shot(11 + static_cast<uint32_t>(i), 0.45f, 1.5f, 0.007f, 750, 0.028f, 190, 80, 0.035f, 0.16f, 1100, 0.13f), 0.084f * static_cast<float>(i) + (i == 3 ? 0.03f : 0), i == 0 ? 1 : 0.8f);
        lean(w, 260, 0.3f);
        normalise(w, 0.75f);
        return w;
    }
    case Cue::Autocannon: {
        Wave w(frames(0.95f));
        for (int i = 0; i < 3; ++i) mix(w, shot(31 + static_cast<uint32_t>(i), 0.6f, 1.2f, 0.011f, 480, 0.055f, 150, 55, 0.07f, 0.22f, 700, 0.2f), 0.125f * static_cast<float>(i), i == 0 ? 1 : 0.85f);
        lean(w, 240, 0.32f);
        normalise(w, 0.85f);
        return w;
    }
    case Cue::Cannon: { Wave w = shot(51, 1.9f, 1.4f, 0.016f, 330, 0.15f, 120, 36, 0.2f, 0.7f, 560, 0.5f); lean(w, 200, 0.4f); normalise(w, 0.95f); return w; }
    case Cue::Howitzer: { Wave w = shot(61, 2.6f, 0.9f, 0.02f, 230, 0.24f, 95, 27, 0.33f, 0.85f, 430, 0.75f); lean(w, 180, 0.38f); normalise(w, 0.95f); return w; }
    case Cue::Launch: {
        Wave w(frames(1.5f));
        Noise n(71);
        Filter f, g;
        for (size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / kSr, x = n();
            const float jet = f.bp(x, slide(700, 2600, t, 0.35f), 0.9f) * std::min(1.0f, t / 0.05f) * decay(t - 0.1f, 0.32f) * (t < 0.1f ? t / 0.1f : 1);
            w[i] = drive(jet * 2.2f + g.lp(x, 260) * 4 * decay(t, 0.09f) + std::sin(kTau * 62 * t) * decay(t, 0.1f));
        }
        fadeEnds(w, 0.1f);
        normalise(w, 0.75f);
        return w;
    }
    case Cue::Naval: {  // a heavy gun over open water: the report, then its echo from the shore
        Wave w(frames(3.4f));
        const Wave first = shot(63, 2.4f, 1.2f, 0.02f, 260, 0.2f, 88, 25, 0.3f, 0.9f, 460, 0.7f);
        mix(w, first, 0, 1);
        Filter f;
        Wave far = first;
        for (float& x : far) x = f.lp(x, 420);
        mix(w, far, 0.62f, 0.3f);
        mix(w, far, 1.05f, 0.16f);
        fadeEnds(w, 0.3f);
        lean(w, 170, 0.4f);
        normalise(w, 0.97f);
        return w;
    }
    case Cue::Torpedo: {  // compressed air, the plunge, bubbles
        Wave w(frames(1.6f));
        Noise n(73);
        Filter f, g, h;
        for (size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / kSr, x = n();
            const float air = f.bp(x, slide(1500, 420, t, 0.18f), 1.2f) * std::min(1.0f, t / 0.012f) * decay(t, 0.13f) * 2.4f;
            const float dive = t > 0.2f ? g.lp(x, slide(1400, 260, t - 0.2f, 0.4f)) * std::min(1.0f, (t - 0.2f) / 0.03f) * decay(t - 0.2f, 0.28f) * 2.6f : 0;
            const float wobble = std::sin(kTau * (170 + 60 * std::sin(kTau * 9 * t)) * t) * (0.5f + 0.5f * std::sin(kTau * 13 * t)) * (t > 0.35f ? decay(t - 0.35f, 0.4f) : 0) * 0.25f;
            w[i] = drive(air + dive + wobble + h.lp(x, 90) * 2 * decay(t, 0.15f));
        }
        fadeEnds(w, 0.12f);
        normalise(w, 0.7f);
        return w;
    }
    case Cue::Splash: {  // a column of water goes up and comes down again as rain
        Wave w(frames(1.9f));
        Noise n(75), m(76);
        Filter f, g, h;
        for (size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / kSr, x = n();
            const float up = f.bp(x, slide(500, 1500, t, 0.3f), 0.7f) * std::min(1.0f, t / 0.02f) * decay(t, 0.22f) * 2.4f;
            const float rain = g.hp(m(), 2300) * std::min(1.0f, std::max(0.0f, t - 0.25f) / 0.35f) * decay(std::max(0.0f, t - 0.6f), 0.38f) * 0.5f;
            w[i] = drive(up + rain + h.lp(x, 120) * 3 * decay(t, 0.12f));
        }
        fadeEnds(w, 0.15f);
        normalise(w, 0.72f);
        return w;
    }
    case Cue::Ricochet: {
        Wave w(frames(0.4f));
        Noise n(81);
        Filter f;
        for (int i = 0; i < 3; ++i) {
            Wave tick(frames(0.12f));
            for (size_t k = 0; k < tick.size(); ++k) { const float t = static_cast<float>(k) / kSr; tick[k] = f.bp(n(), 1500 + 700 * static_cast<float>(i), 1.2f) * decay(t, 0.014f) * 2; }
            mix(w, tick, 0.07f * static_cast<float>(i), 0.9f);
        }
        mix(w, clank(1900, 0.25f, 0.03f), 0.07f, 0.12f);
        normalise(w, 0.45f);
        return w;
    }
    case Cue::Hit: { Wave w = explosion(91, 1.3f, 0.6f); mix(w, clank(410, 0.5f, 0.07f), 0.004f, 0.16f); lean(w, 220, 0.45f); normalise(w, 0.8f); return w; }
    case Cue::Blast: { Wave w = explosion(101, 2.6f, 1.05f); lean(w, 200, 0.45f); normalise(w, 0.95f); return w; }
    case Cue::Collapse: {
        Wave w = explosion(111, 4.6f, 1.6f);
        mix(w, explosion(112, 2.4f, 0.9f), 0.45f, 0.6f);
        mix(w, explosion(113, 2.4f, 0.7f), 1.05f, 0.45f);
        for (int i = 0; i < 5; ++i) mix(w, clank(170 + 47 * static_cast<float>(i * i % 5), 0.9f, 0.13f), 0.3f + 0.31f * static_cast<float>(i), 0.1f);
        fadeEnds(w, 0.3f);
        lean(w, 190, 0.45f);
        normalise(w, 0.98f);
        return w;
    }
    case Cue::Whistle: {  // a bomb on its way down
        Wave w(frames(0.95f));
        Noise n(115);
        Filter f;
        float phase = 0;
        for (size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / kSr, tone = slide(1750, 620, t, 0.55f), env = std::min(1.0f, t / 0.12f);
            phase += tone / kSr;
            w[i] = (std::sin(kTau * phase) * 0.55f + f.bp(n(), tone * 1.2f, 3) * 1.1f) * env * (0.5f + 0.5f * t);
        }
        fadeEnds(w, 0.08f);
        normalise(w, 0.35f);
        return w;
    }
    case Cue::Bomb: { Wave w = explosion(117, 3.6f, 1.45f); mix(w, explosion(118, 2.0f, 0.7f), 0.03f, 0.55f); fadeEnds(w, 0.25f); lean(w, 190, 0.45f); normalise(w, 0.98f); return w; }
    case Cue::Place: {
        Wave w = shot(121, 0.9f, 0.2f, 0.01f, 260, 0.06f, 110, 45, 0.11f, 0.12f, 500, 0.15f);
        mix(w, clank(235, 0.7f, 0.12f), 0.015f, 0.35f);
        mix(w, clank(310, 0.6f, 0.09f), 0.17f, 0.22f);
        lean(w, 200, 0.5f);
        normalise(w, 0.7f);
        return w;
    }
    case Cue::Built: { Wave w(frames(1.3f)); mix(w, bell(hz(12), 1.0f, 0.24f), 0, 0.8f); mix(w, bell(hz(19), 1.1f, 0.32f), 0.13f, 1); normalise(w, 0.45f); return w; }
    case Cue::Ready: { Wave w(frames(0.6f)); mix(w, squelch(131, 0.09f), 0, 0.6f); mix(w, blip(880, 890, 0.08f), 0.1f, 0.6f); mix(w, blip(1175, 1180, 0.12f), 0.21f, 0.6f); mix(w, squelch(132, 0.13f), 0.34f, 0.5f); normalise(w, 0.4f); return w; }
    case Cue::Horn: {  // two low reeds a fourth apart
        Wave w(frames(1.9f));
        Filter f;
        float a = 0, c = 0;
        for (size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / kSr, env = std::min({1.0f, t / 0.09f, std::max(0.0f, 1.45f - t) / 0.3f}), bend = 1 - 0.02f * std::exp(-t * 9);
            a += 98 * bend / kSr; a -= std::floor(a);
            c += 131 * bend / kSr; c -= std::floor(c);
            w[i] = f.lp((a < 0.42f ? 1.0f : -0.7f) + 0.8f * (c < 0.45f ? 1.0f : -0.8f), 620 + 260 * env) * env;
        }
        fadeEnds(w, 0.1f);
        normalise(w, 0.42f);
        return w;
    }
    case Cue::Research: { Wave w(frames(1.9f)); const float tones[] = {12, 16, 19, 24}; for (int i = 0; i < 4; ++i) mix(w, bell(hz(tones[i]), 1.3f, 0.35f), 0.11f * static_cast<float>(i), 0.8f); normalise(w, 0.45f); return w; }
    case Cue::City: case Cue::CityLost: case Cue::Victory: case Cue::Defeat: {
        const bool good = c == Cue::City || c == Cue::Victory, last = c == Cue::Victory || c == Cue::Defeat;
        Score s(last ? 7.5f : 2.6f);
        const Table t = harmonics(14, 1.15f, 0.9f);
        const std::vector<Note> notes = !last ? (good ? std::vector<Note>{{0, 0, 0.16f}, {0.2f, 5, 0.16f}, {0.4f, 7, 0.16f}, {0.6f, 12, 0.9f}} : std::vector<Note>{{0, 8, 0.3f}, {0.36f, 7, 0.3f}, {0.72f, 1, 0.9f}})
                                              : (good ? std::vector<Note>{{0, 0, 0.35f}, {0.4f, 0, 0.12f}, {0.55f, 0, 0.12f}, {0.7f, 7, 0.6f}, {1.4f, 8, 0.3f}, {1.75f, 7, 0.3f}, {2.1f, 12, 0.6f}, {2.8f, 16, 2.6f}}
                                                      : std::vector<Note>{{0, 7, 0.9f}, {1, 5, 0.9f}, {2, 4, 0.9f}, {3, 1, 0.9f}, {4, 0, 2}});
        for (const Note& x : notes) {
            horns(s, t, x.beat, x.beats, x.tone, 0.5f);
            horns(s, t, x.beat, x.beats, x.tone - 12, 0.4f);
            if (last && x.beats > 0.5f) horns(s, t, x.beat, x.beats, x.tone + (good ? -5.0f : -7.0f), 0.3f);
        }
        const Wave boom = drum(95, 48, 0.3f, 0.5f, 141);
        for (const Note& x : notes) if (x.beats > 0.25f) s.add(boom, x.beat, good ? 0.5f : 0.35f, 0.5f);
        s.reverb(0.6f);
        Wave w(s.n);
        for (size_t i = 0; i < s.n; ++i) w[i] = (s.w[i * 2] + s.w[i * 2 + 1]) / 2;
        // The canvas wraps; a cue must not, so its start stays clean.
        for (size_t i = 0; i < 200; ++i) w[i] *= static_cast<float>(i) / 200;
        fadeEnds(w, 0.5f);
        normalise(w, last ? 0.8f : 0.6f);
        return w;
    }
    case Cue::Alarm: {
        Wave w(frames(1.7f));
        Filter f;
        float phase = 0;
        for (size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / kSr, u = std::fmod(t, 0.8f) / 0.8f;
            phase += (430 + 230 * u) / kSr;
            phase -= std::floor(phase);
            w[i] = f.lp(phase * 2 - 1, 1500) * std::min({1.0f, u / 0.04f, (1 - u) / 0.08f}) * (t < 1.6f ? 1 : 0);
        }
        normalise(w, 0.4f);
        return w;
    }
    case Cue::Cash: {  // valves close, the counter turns
        Wave w(frames(0.9f));
        mix(w, clank(520, 0.4f, 0.05f), 0, 0.35f);
        mix(w, bell(2350, 0.5f, 0.1f), 0.09f, 0.6f);
        mix(w, bell(3135, 0.6f, 0.16f), 0.17f, 0.6f);
        normalise(w, 0.35f);
        return w;
    }
    case Cue::Radio: {  // a channel opens, two short tones, and closes
        Wave w(frames(0.72f));
        mix(w, squelch(211, 0.12f), 0, 0.75f);
        mix(w, blip(1240, 1250, 0.07f), 0.13f, 0.55f);
        mix(w, blip(1650, 1660, 0.09f), 0.24f, 0.55f);
        mix(w, squelch(212, 0.22f), 0.4f, 0.55f);
        normalise(w, 0.36f);
        return w;
    }
    case Cue::Goal: { Wave w(frames(2.0f)); const float tones[] = {7, 12, 19, 16}; for (int i = 0; i < 4; ++i) mix(w, bell(hz(tones[i]), 1.4f, 0.4f), 0.13f * static_cast<float>(i), 0.8f); mix(w, bell(hz(0), 1.4f, 0.5f), 0.26f, 0.6f); normalise(w, 0.5f); return w; }
    case Cue::Click: { Wave w(frames(0.07f)); mix(w, blip(1900, 900, 0.03f), 0, 1); mix(w, squelch(151, 0.02f), 0, 0.5f); normalise(w, 0.3f); return w; }
    case Cue::Deny: { Wave w(frames(0.34f)); mix(w, blip(196, 185, 0.13f), 0, 1); mix(w, blip(165, 155, 0.17f), 0.15f, 1); for (float& x : w) x = drive(x * 3); normalise(w, 0.35f); return w; }
    case Cue::Select: { Wave w(frames(0.16f)); mix(w, squelch(161, 0.05f), 0, 0.35f); mix(w, blip(990, 1320, 0.07f), 0.03f, 0.7f); normalise(w, 0.28f); return w; }
    case Cue::Order: { Wave w(frames(0.26f)); mix(w, blip(1320, 1320, 0.05f), 0, 0.7f); mix(w, blip(990, 990, 0.06f), 0.07f, 0.7f); mix(w, squelch(171, 0.1f), 0.13f, 0.5f); normalise(w, 0.3f); return w; }
    // What is selected answers in its own way, short and not loud.
    case Cue::Foot: return parts(0.62f, 0.34f, {{rattle(301, 0.34f, 5, 1500, 0.012f), 0, 0.8f}, {clank(2100, 0.1f, 0.012f), 0.16f, 0.3f}, {voice(302 + gTake * 7, 2, 128 * vary(0.1f), -0.1f), 0.24f, 0.8f}});
    case Cue::Armour: { Wave w = parts(0.95f, 0.42f, {{rev(311, 0.9f, 26 * vary(0.08f), 62 * vary(0.08f), 2.6f), 0, 1}, {clank(260, 0.4f, 0.05f), 0.04f, 0.22f}}); lean(w, 130, 0.5f); return w; }
    case Cue::Guns: return parts(0.9f, 0.42f, {{clank(170, 0.7f, 0.11f), 0, 0.8f}, {rattle(321, 0.3f, 3, 700, 0.03f), 0.16f, 0.7f}, {clank(330, 0.4f, 0.05f), 0.36f, 0.75f}, {squelch(322, 0.1f), 0.5f, 0.3f}});  // the breech opens, a shell goes in, it closes
    case Cue::Lock: return parts(0.62f, 0.3f, {{blip(1450, 1450, 0.06f), 0, 0.7f}, {blip(1450, 1450, 0.06f), 0.13f, 0.75f}, {blip(1930, 1940, 0.24f), 0.26f, 0.9f}, {whine(331, 0.5f, 240, 330, 0.3f), 0, 0.35f}});  // a seeker finds its tone
    case Cue::Rotary: {
        Wave w(frames(0.95f));
        Noise n(341);
        Filter a, b;
        for (size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / kSr, u = t * 15 - std::floor(t * 15), env = std::sin(kTau / 2 * std::min(1.0f, t / 0.93f));
            w[i] = (drive(a.bp(n(), 460, 0.8f) * 3 * (1 - std::exp(-u * 45)) * std::exp(-u * 6)) + b.bp(n(), 2900, 9) * 0.12f) * env;
        }
        mix(w, squelch(342, 0.1f), 0.62f, 0.35f);
        normalise(w, 0.4f);
        return w;
    }
    case Cue::Turbine: return parts(1.05f, 0.36f, {{whine(351, 1.0f, 480, 1650, 1.1f), 0, 1}, {squelch(352, 0.09f), 0.04f, 0.3f}});
    case Cue::Ship: return parts(1.15f, 0.36f, {{bell(587, 1.0f, 0.3f), 0, 0.7f}, {bell(587, 0.9f, 0.3f), 0.2f, 0.75f}, {rattle(361, 0.9f, 2, 420, 0.16f), 0.1f, 0.3f}});  // two strokes of the ship's bell
    case Cue::Rig: return parts(0.85f, 0.36f, {{rev(371, 0.8f, 20, 38, 1.4f), 0, 0.9f}, {clank(620, 0.4f, 0.06f), 0.22f, 0.35f}, {squelch(372, 0.18f), 0.4f, 0.3f}});
    case Cue::Elite: return parts(1.15f, 0.42f, {{drum(92, 50, 0.12f, 0.4f, 381), 0, 0.8f}, {bell(hz(0), 0.9f, 0.22f), 0.02f, 0.35f}, {bell(hz(7), 0.9f, 0.26f), 0.1f, 0.35f}, {voice(382, 3, 104, -0.15f), 0.24f, 0.8f}});  // the heavy ones
    case Cue::Command: return parts(1.0f, 0.36f, {{rattle(391, 0.4f, 9, 2600, 0.006f), 0, 0.5f}, {blip(880, 880, 0.05f), 0.08f, 0.4f}, {blip(1320, 1320, 0.05f), 0.2f, 0.4f}, {voice(392, 4, 118, 0.05f), 0.3f, 0.7f}, {bell(hz(12), 0.6f, 0.2f), 0, 0.25f}});
    case Cue::Barracks: return parts(1.0f, 0.36f, {{rattle(401, 0.95f, 4, 380, 0.04f), 0, 0.9f}, {rattle(402, 0.95f, 4, 1700, 0.012f), 0.01f, 0.35f}, {voice(403, 1, 150, 0.35f, 0.24f), 0.5f, 0.6f}});  // four steps and a shout
    case Cue::Works: return parts(1.05f, 0.38f, {{clank(480, 0.5f, 0.07f), 0, 0.7f}, {clank(505, 0.5f, 0.06f), 0.22f, 0.6f}, {rattle(411, 0.4f, 13, 1900, 0.008f), 0.45f, 0.8f}, {whine(412, 0.5f, 300, 520, 0.4f), 0.42f, 0.3f}});  // hammer and wrench
    case Cue::Airfield: return parts(1.25f, 0.34f, {{whine(421, 1.2f, 340, 900, 1.2f), 0, 0.7f}, {voice(422, 4, 124, -0.1f), 0.2f, 0.7f}, {squelch(423, 0.1f), 0.72f, 0.4f}});  // the tower speaks
    case Cue::Scope: return parts(1.2f, 0.32f, {{bell(1175, 1.1f, 0.3f), 0, 0.8f}, {bell(1175, 0.7f, 0.2f), 0.42f, 0.22f}, {whine(431, 0.6f, 190, 190, 0.1f), 0, 0.2f}});
    case Cue::Hum: { Wave w(frames(0.8f)); for (size_t i = 0; i < w.size(); ++i) { const float t = static_cast<float>(i) / kSr; w[i] = drive((std::sin(kTau * 100 * t) + 0.5f * std::sin(kTau * 200 * t) + 0.35f * std::sin(kTau * 300 * t)) * 1.5f) * std::sin(kTau / 2 * t / 0.8f); } mix(w, clank(880, 0.2f, 0.03f), 0.02f, 0.25f); normalise(w, 0.34f); return w; }
    case Cue::Lab: return parts(0.95f, 0.3f, {{bell(hz(24), 0.6f, 0.12f), 0, 0.6f}, {bell(hz(28), 0.6f, 0.12f), 0.09f, 0.6f}, {bell(hz(31), 0.7f, 0.18f), 0.18f, 0.6f}, {rattle(441, 0.4f, 8, 3000, 0.005f), 0.3f, 0.3f}});
    case Cue::Oil: return parts(1.0f, 0.36f, {{clank(210, 0.6f, 0.09f), 0, 0.5f}, {rattle(451, 0.9f, 6, 330, 0.05f), 0.08f, 0.9f}, {squelch(452, 0.4f), 0.35f, 0.35f}});
    case Cue::Dock: return parts(1.2f, 0.36f, {{clank(140, 1.0f, 0.2f), 0, 0.7f}, {bell(440, 0.9f, 0.3f), 0.28f, 0.5f}, {rattle(461, 0.8f, 3, 420, 0.14f), 0.2f, 0.35f}});
    // Orders: each has its own melody of speech and its own tones, so that they are told apart without a word.
    case Cue::Go: { Wave w = onAir(501, 3, 126, -0.12f, 0.34f); mix(w, blip(1320, 1330, 0.05f), 0, 0.16f); return w; }
    case Cue::Strike: { Wave w = onAir(511, 4, 142, 0.18f, 0.4f); mix(w, blip(740, 720, 0.07f), 0, 0.24f); mix(w, blip(740, 720, 0.07f), 0.1f, 0.24f); return w; }
    case Cue::Guard: { Wave w = onAir(521, 3, 108, -0.22f, 0.36f); mix(w, clank(300, 0.25f, 0.04f), 0, 0.09f); return w; }
    case Cue::Rally: { Wave w = onAir(531, 2, 120, -0.05f, 0.34f); mix(w, blip(988, 988, 0.06f), 0, 0.2f); mix(w, blip(1318, 1318, 0.1f), 0.08f, 0.2f); return w; }
    case Cue::Mission: { Wave w = onAir(541, 6, 114, -0.15f, 0.4f); mix(w, drum(100, 52, 0.12f, 0.4f, 542), 0, 0.3f); return w; }
    case Cue::Siren: {  // the hand siren of a base: winds up, hangs, runs down
        Wave w(frames(3.4f));
        Filter f;
        float p = 0, q = 0;
        for (size_t i = 0; i < w.size(); ++i) {
            const float t = static_cast<float>(i) / kSr, up = t < 1.1f ? 1 - std::exp(-t * 3.4f) : t < 2.0f ? 0.976f : 0.976f * std::exp(-(t - 2) * 0.9f), tone = 190 + 330 * up;
            p += tone / kSr; p -= std::floor(p);
            q += tone * 1.2f / kSr; q -= std::floor(q);
            w[i] = f.lp((p < 0.5f ? 1.0f : -1.0f) + 0.7f * (q < 0.5f ? 1.0f : -1.0f), 1500) * std::min(1.0f, t / 0.1f) * std::min(1.0f, (3.4f - t) / 0.9f);
        }
        normalise(w, 0.42f);
        return w;
    }
    case Cue::Contact: return parts(1.3f, 0.36f, {{bell(1480, 0.8f, 0.16f), 0, 0.7f}, {bell(1480, 0.8f, 0.16f), 0.24f, 0.7f}, {bell(1480, 0.9f, 0.22f), 0.48f, 0.7f}, {squelch(551, 0.2f), 0.75f, 0.25f}});
    case Cue::Chatter: return onAir(561 + gTake * 17, 6 + static_cast<int>(gTake) * 2, 122 + 14 * static_cast<float>(gTake), gTake == 1 ? 0.2f : -0.12f, 0.3f);
    case Cue::Far: {  // guns beyond the horizon: only the deep part of them arrives
        Wave w(frames(3.2f));
        for (int i = 0; i < 3; ++i) mix(w, explosion(571 + static_cast<uint32_t>(i), 2.2f, 1.5f), 0.31f * static_cast<float>(i) * vary(0.3f), 1 - 0.25f * static_cast<float>(i));
        Filter f;
        for (float& x : w) x = f.lp(x, 420);
        lean(w, 120, 0.25f);
        fadeEnds(w, 0.6f);
        normalise(w, 0.6f);
        return w;
    }
    case Cue::Count: break;
    }
    return {};
}

Wave loop(Loop l) {
    gTake = 0;
    const float seconds = l == Loop::Pump ? 6.0f : 8.0f, over = 1.0f;
    Wave w(frames(seconds + over));
    Noise n(200 + static_cast<uint32_t>(l));
    Filter a, b, c;
    float gust = 0, phase = 0, knock = 0;
    for (size_t i = 0; i < w.size(); ++i) {
        const float t = static_cast<float>(i) / kSr, x = n(), turn = kTau * t / seconds;
        switch (l) {
        case Loop::Wind: {
            gust = 0.55f + 0.25f * std::sin(2 * turn + 1) + 0.2f * std::sin(5 * turn);
            w[i] = a.bp(x, 260 + 340 * gust, 1.1f) * gust + b.lp(x, 130) * 1.6f + c.bp(x, 2100 + 900 * gust, 3) * 0.05f * gust;
            break;
        }
        case Loop::Engines: {  // several diesels: firing pulses at close but unequal rates, exhaust noise on top
            float v = 0;
            for (int k = 0; k < 4; ++k) {
                const float f = std::round((24 + 5.3f * static_cast<float>(k)) * seconds) / seconds, u = t * f - std::floor(t * f);
                v += (std::exp(-u * 7) - 0.14f) * (0.8f + 0.2f * std::sin(static_cast<float>(3 + k) * turn));
            }
            w[i] = a.lp(v, 420) * 1.1f + b.lp(x * std::max(0.0f, v), 1100) * 0.55f + c.bp(x, 2600, 2) * 0.05f;
            break;
        }
        case Loop::Tracks: {  // links running over the sprocket, the big engine under them
            const float link = t * 21 - std::floor(t * 21), fire = t * 34 - std::floor(t * 34);
            w[i] = a.bp(x, 1700 + 250 * std::sin(3 * turn), 2.5f) * std::exp(-link * 9) * 0.5f + b.lp(std::exp(-fire * 6) - 0.16f, 300) * 1.3f + c.bp(x, 620, 1.2f) * std::exp(-link * 5) * 0.4f;
            break;
        }
        case Loop::Plant:
            w[i] = (std::sin(kTau * 50 * t) + 0.6f * std::sin(kTau * 100 * t) + 0.35f * std::sin(kTau * 150 * t) + 0.2f * std::sin(kTau * 250 * t)) * 0.3f + a.bp(x, 720 + 60 * std::sin(3 * turn), 1.5f) * 0.35f + b.hp(x, 5200) * 0.05f;
            break;
        case Loop::Pump: {  // the walking beam: a motor, a creak on the way up, a thud on the way down
            const float u = std::fmod(t, 3.0f) / 3;
            phase += (310 + 90 * std::sin(kTau * u)) / kSr;
            const float creak = std::sin(kTau * phase + 2.5f * std::sin(kTau * phase * 0.503f)) * std::exp(-std::pow((u - 0.3f) / 0.07f, 2.0f)) * (0.6f + 0.4f * std::sin(kTau * 27 * t));
            if (u < 1.0f / (3 * kSr) * 1.5f) knock = 1;
            knock *= 0.99965f;
            w[i] = a.lp(x, 160) * 0.8f + (std::sin(kTau * 50 * t) + 0.5f * std::sin(kTau * 100 * t)) * 0.16f + b.bp(creak, 700, 0.8f) * 0.22f + std::sin(kTau * 58 * t) * knock * 0.4f + c.bp(x, 1250, 4) * knock * knock * 0.35f;
            break;
        }
        case Loop::Rotor: {  // blades slapping the air, the turbine above them
            const float u = t * 17 - std::floor(t * 17), v = (1 - std::exp(-u * 45)) * std::exp(-u * 6) * (0.88f + 0.12f * std::sin(5 * turn));
            w[i] = drive((a.bp(x, 460, 0.8f) * 2.4f + std::sin(kTau * 88 * t) * 0.7f) * v * 1.6f) + b.bp(x, 3100, 9) * 0.10f + c.lp(x, 320) * 0.5f;
            break;
        }
        case Loop::Jets: {  // a torn, uneven roar
            gust = 0.8f + 0.12f * std::sin(3 * turn) + 0.08f * std::sin(11 * turn + 1);
            w[i] = drive(a.lp(x, 520 + 160 * gust) * 2.6f * gust) + b.bp(x, 1500, 0.6f) * 0.55f * gust + c.bp(x, 5400, 10) * 0.07f;
            break;
        }
        case Loop::Waves: {  // two swells of different length running up the beach
            const float s1 = std::pow(0.5f + 0.5f * std::sin(2 * turn), 2.2f), s2 = std::pow(0.5f + 0.5f * std::sin(3 * turn + 2.1f), 2.6f);
            w[i] = a.bp(x, 420 + 520 * s1, 0.6f) * (0.12f + s1) * 1.1f + b.hp(x, 2600) * (0.02f + 0.22f * s2 * s2) + c.lp(x, 210) * (0.7f + 0.8f * s2);
            break;
        }
        case Loop::Ships: {  // slow marine diesels and the wash along the hull
            float v = 0;
            for (int k = 0; k < 3; ++k) {
                const float f = std::round((11 + 2.6f * static_cast<float>(k)) * seconds) / seconds, u = t * f - std::floor(t * f);
                v += (std::exp(-u * 5) - 0.19f) * (0.85f + 0.15f * std::sin(static_cast<float>(2 + k) * turn));
            }
            w[i] = a.lp(v, 260) * 1.3f + b.bp(x, 640 + 120 * std::sin(3 * turn), 0.7f) * (0.3f + 0.1f * std::sin(5 * turn)) + c.lp(x, 150) * 0.6f;
            break;
        }
        case Loop::Count: break;
        }
    }
    // The last second fades into the first, which closes the loop.
    const size_t m = frames(over), len = w.size() - m;
    for (size_t i = 0; i < m; ++i) { const float k = static_cast<float>(i) / static_cast<float>(m); w[i] = w[i] * std::sqrt(k) + w[len + i] * std::sqrt(1 - k); }
    w.resize(len);
    if (l != Loop::Wind && l != Loop::Waves) {
        Wave twice = w;  // filtered on the second pass, so the seam stays closed
        twice.insert(twice.end(), w.begin(), w.end());
        lean(twice, 190, l == Loop::Engines ? 0.3f : 0.4f);
        std::copy(twice.begin() + static_cast<std::ptrdiff_t>(len), twice.end(), w.begin());
    }
    normalise(w, 0.7f);
    return w;
}

// Two pieces on one progression in the mode of D Hijaz (D Eb F# G A Bb C), eight chords long.
Wave music(bool battle) {
    Score s(kMusicSeconds);
    const float chord = kMusicSeconds / 8;
    constexpr float kChords[8][4] = {{-12, -5, 0, 7}, {-12, -5, 0, 7}, {-11, -4, 1, 8}, {-12, -5, 4, 7}, {-7, 0, 5, 8}, {-12, -5, 0, 7}, {-14, -7, 1, 5}, {-12, -5, 4, 7}};
    const Table strings = harmonics(10, 1.5f, 0.8f), brass = harmonics(13, 1.2f, 0.9f), low = harmonics(9, 1.1f, 1);

    for (int c = 0; c < 8; ++c)  // a slow bed of strings under both
        for (int k = 0; k < 4; ++k)
            for (int v = 0; v < 3; ++v)
                s.note(strings, chord * static_cast<float>(c) + 0.05f * static_cast<float>(v), chord - 0.2f, hz(kChords[c][k]) * (1 + 0.003f * static_cast<float>(v - 1)), (battle ? 0.028f : 0.045f) * (k == 3 ? 0.6f : 1), 0.25f + 0.25f * static_cast<float>(v), 1.6f, 1.8f, 0.0015f);

    if (!battle) {
        const float beat = 60.0f / 72;
        const Note oud[] = {{0, 0, 2}, {1, 7, 2}, {1.5f, 8, 1}, {2, 7, 2}, {3, 5, 1}, {3.5f, 4, 1}, {4, 5, 2}, {5, 4, 1}, {5.5f, 1, 1}, {6, 0, 3}, {13, 7, 1}, {13.5f, 5, 1}, {14, 4, 2},
                            {16, 8, 2}, {17, 10, 1}, {17.5f, 8, 1}, {18, 7, 2}, {19, 8, 1}, {19.5f, 7, 1}, {20, 5, 2}, {21, 4, 2}, {22, 5, 1}, {22.5f, 4, 1}, {23, 1, 2},
                            {24, 0, 2}, {25, 4, 1}, {25.5f, 5, 1}, {26, 7, 3}, {28, 8, 1}, {28.5f, 7, 1}, {29, 5, 2}, {30, 7, 3},
                            {32, 12, 2}, {33, 10, 1}, {33.5f, 8, 1}, {34, 10, 2}, {35, 8, 1}, {35.5f, 7, 1}, {36, 8, 2}, {37, 7, 2}, {38, 5, 3},
                            {45, 0, 1}, {45.5f, 1, 1}, {46, 4, 2}, {48, 5, 2}, {49, 4, 1}, {49.5f, 5, 1}, {50, 7, 2}, {51, 5, 1}, {51.5f, 4, 1}, {52, 1, 2}, {53, 4, 1}, {53.5f, 1, 1}, {54, 0, 4}, {60, -5, 2}, {61, 0, 2}, {62, 4, 2}, {63, 1, 2}};
        uint32_t seed = 300;
        for (const Note& x : oud) s.add(pluck(hz(x.tone), 0.5f + x.beats * beat, ++seed), x.beat * beat, 0.42f, 0.42f);
        const Note line[] = {{8, 19, 4}, {12, 17, 4}, {24, 16, 6}, {40, 19, 3}, {43, 20, 1}, {44, 19, 4}, {56, 16, 4}, {60, 13, 2}, {62, 12, 2}};
        for (const Note& x : line) s.note(strings, x.beat * beat, x.beats * beat - 0.1f, hz(x.tone), 0.055f, 0.65f, 0.7f, 0.9f, 0.004f);
        const Wave dum = drum(120, 62, 0.22f, 0.25f, 401), tick = tak(402, 1500, 0.035f);
        for (int bar = 0; bar < 16; ++bar) {
            const float at = static_cast<float>(bar * 4) * beat;
            s.add(dum, at, 0.32f, 0.5f);
            if (bar % 2) s.add(dum, at + 2.5f * beat, 0.2f, 0.5f);
            if (bar >= 4) for (float b : {1.0f, 2.0f, 3.5f}) s.add(tick, at + b * beat, 0.05f + 0.02f * static_cast<float>(bar % 3), 0.6f);
        }
        s.reverb(0.55f);
    } else {
        const float beat = 60.0f / 108;
        constexpr float kRiff[8][8] = {{0, 0, 1, 0, 4, 0, 1, 0}, {0, 0, 1, 0, 5, 4, 1, 0}, {1, 1, 4, 1, 5, 1, 4, 1}, {0, 0, 4, 0, 7, 5, 4, 1},
                                       {5, 5, 7, 5, 8, 5, 7, 5}, {0, 0, 1, 0, 4, 0, 1, 0}, {-2, -2, 1, -2, 5, -2, 1, -2}, {0, 0, 4, 0, 7, 0, 4, 1}};
        for (int i = 0; i < 192; ++i) {  // low strings, short and driving
            const float tone = kRiff[i / 24][i % 8], accent = i % 8 == 0 ? 1.0f : i % 2 ? 0.62f : 0.78f;
            for (int k = 0; k < 2; ++k) s.note(low, 0.5f * beat * static_cast<float>(i), 0.11f, hz(tone - (k ? 0.0f : 12.0f)), 0.13f * accent, k ? 0.62f : 0.4f, 0.008f, 0.09f);
        }
        const Note theme[] = {{12, 0, 3}, {15, 7, 1}, {16, 8, 3}, {19, 7, 1}, {20, 5, 2}, {22, 4, 2}, {24, 1, 3}, {27, 5, 1}, {28, 8, 3}, {31, 7, 1}, {32, 5, 2}, {34, 4, 2}, {36, 0, 6}, {44, 4, 2}, {46, 7, 2},
                              {48, 5, 3}, {51, 8, 1}, {52, 10, 3}, {55, 8, 1}, {56, 7, 2}, {58, 5, 2}, {60, 7, 6}, {68, 4, 2}, {70, 5, 2}, {72, 8, 3}, {75, 7, 1}, {76, 5, 3}, {79, 4, 1}, {80, 1, 4}, {84, 0, 5}, {90, 4, 5}};
        for (const Note& x : theme) {
            horns(s, brass, x.beat * beat, x.beats * beat - 0.08f, x.tone, 0.2f);
            horns(s, brass, x.beat * beat, x.beats * beat - 0.08f, x.tone + 12, x.beat >= 48 ? 0.13f : 0.07f);
        }
        const Wave boom = drum(115, 46, 0.34f, 0.7f, 411), dum = drum(150, 78, 0.16f, 0.5f, 412), tick = tak(413, 1300, 0.04f), snare = tak(414, 2100, 0.07f);
        for (int bar = 0; bar < 24; ++bar) {
            const float at = static_cast<float>(bar * 4) * beat;
            s.add(boom, at, 0.55f, 0.5f);
            if (bar % 3 == 2) s.add(boom, at + 3.5f * beat, 0.4f, 0.5f);
            for (float b : {0.0f, 2.0f}) s.add(dum, at + b * beat, 0.3f, 0.42f);  // the maqsum: dum tak, tak dum, tak
            for (float b : {0.5f, 1.5f, 3.0f}) s.add(tick, at + b * beat, 0.16f, 0.62f);
            if (bar >= 6) for (float b : {1.0f, 3.0f}) s.add(snare, at + b * beat, 0.14f, 0.5f);
            if (bar % 6 == 5) for (int k = 0; k < 8; ++k) s.add(snare, at + (2 + 0.25f * static_cast<float>(k)) * beat, 0.04f + 0.02f * static_cast<float>(k), 0.5f);
        }
        s.reverb(0.35f);
    }
    Wave twice = s.w;
    twice.insert(twice.end(), s.w.begin(), s.w.end());
    lean(twice, 170, battle ? 0.42f : 0.45f, 2);
    std::copy(twice.begin() + static_cast<std::ptrdiff_t>(s.w.size()), twice.end(), s.w.begin());
    // Even loudness for both, then a gentle ceiling.
    double sum = 0;
    for (float x : s.w) sum += static_cast<double>(x) * x;
    const float gain = (battle ? 0.15f : 0.11f) / static_cast<float>(std::sqrt(sum / static_cast<double>(s.w.size())));
    for (float& x : s.w) x = drive(x * gain);
    return s.w;
}

}  // namespace synth
