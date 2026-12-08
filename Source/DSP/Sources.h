#pragma once
#include "Common.h"

namespace tmt
{
/** Per-block control values handed to a sound source. */
struct SourceControl
{
    float freq = 440, timbre = 0.5f, color = 0.5f, spread = 0.1f, width = 0.5f;
    int unison = 1;
    float sampleRate = 48000;
    const SampleData* sample = nullptr;
    float start = 0.0f, end = 1.0f;     // sample region (normalised)
    bool loop = false, reverse = false;
    float speed = 1.0f;                 // Granular Sample playhead speed (1 = original speed)
    bool  speedFollowsPitch = false;    // playhead speed scales with the played pitch (tape-style)
    float gainScale = 1.0f;
};

//==============================================================================
/** Virtual-analog oscillator: continuous wave morph (sine > tri > saw > pulse) with up to 8 unison voices. */
class VAGen
{
public:
    static constexpr int kMaxU = 8;

    void start (FastRandom& rnd, int unison) noexcept
    {
        for (int i = 0; i < kMaxU; ++i)
            phase[i] = unison > 1 ? rnd.uni() : 0.0f;
    }

    void render (float* L, float* R, int n, const SourceControl& c) noexcept
    {
        const int   U    = std::clamp (c.unison, 1, kMaxU);
        const float det  = 60.0f * std::pow (clamp01 (c.spread), 1.5f);      // cents at the outermost voice
        const float t    = clamp01 (c.timbre) * 3.0f;
        const int   seg  = std::min (2, (int) t);
        const float frac = t - (float) seg;
        const float pw   = 0.05f + 0.9f * clamp01 (c.color);
        const float norm = 1.0f / std::sqrt ((float) U);

        for (int u = 0; u < U; ++u)
        {
            const float pos = U > 1 ? (2.0f * (float) u / (float) (U - 1) - 1.0f) : 0.0f;
            const float dt  = std::min (0.49f, c.freq * std::exp2 (pos * det / 1200.0f) / c.sampleRate);
            float gl, gr;
            panGains (pos * c.width, gl, gr);
            gl *= norm; gr *= norm;

            float p = phase[u];
            for (int i = 0; i < n; ++i)
            {
                float s = shape (seg, p, dt, pw);
                if (frac > 0.001f)
                    s += (shape (seg + 1, p, dt, pw) - s) * frac;
                L[i] += s * gl;
                R[i] += s * gr;
                p += dt;
                if (p >= 1.0f) p -= 1.0f;
            }
            phase[u] = p;
        }
    }

    static inline float blep (float t, float dt) noexcept
    {
        if (t < dt)        { t /= dt;           return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }

    static inline float shape (int k, float p, float dt, float pw) noexcept
    {
        switch (k)
        {
            case 0:  return std::sin (kTwoPi * p);
            case 1:  return 4.0f * std::abs (p - 0.5f) - 1.0f;
            case 2:  return 2.0f * p - 1.0f - blep (p, dt);
            default:
            {
                float s = p < pw ? 1.0f : -1.0f;
                s += blep (p, dt);
                float q = p + 1.0f - pw;
                if (q >= 1.0f) q -= 1.0f;
                s -= blep (q, dt);
                return s - (2.0f * pw - 1.0f);
            }
        }
    }

private:
    float phase[kMaxU] {};
};

//==============================================================================
/** Additive engine: up to 64 sine partials (recursive rotators) with tilt, odd/even balance,
    inharmonic stretch and per-partial stereo placement. */
class AddGen
{
public:
    static constexpr int kMaxP = 64;

    void start (FastRandom& rnd) noexcept
    {
        for (int k = 0; k < kMaxP; ++k)
        {
            const float ph = rnd.uni() * kTwoPi;
            re[k] = std::cos (ph); im[k] = std::sin (ph);
            amp[k] = 0.0f;
        }
    }

    void render (float* L, float* R, int n, const SourceControl& c) noexcept
    {
        const int   P     = std::clamp (c.unison * 8, 8, kMaxP);
        const float tilt  = 2.6f - 2.4f * clamp01 (c.timbre);
        const float oddG  = std::min (1.0f, 2.0f * clamp01 (c.color));
        const float evenG = std::min (1.0f, 2.0f * (1.0f - clamp01 (c.color)));
        const float sp    = clamp01 (c.spread);
        const float B     = sp * sp * sp * 0.01f;
        const float nyq   = 0.45f * c.sampleRate;

        float target[kMaxP], w[kMaxP];
        float sumSq = 0.0f;
        for (int k = 0; k < kMaxP; ++k)
        {
            const float kk = (float) (k + 1);
            const float f  = c.freq * kk * std::sqrt (1.0f + B * kk * kk);
            w[k] = kTwoPi * std::min (f, nyq) / c.sampleRate;
            float a = 0.0f;
            if (k < P && f < nyq)
            {
                a = std::pow (kk, -tilt) * clamp01 ((nyq - f) / (0.05f * c.sampleRate));
                if (k > 0) a *= ((k + 1) % 2 == 1) ? oddG : evenG;
            }
            target[k] = a;
            sumSq += a * a;
        }
        const float norm = sumSq > 1.0e-9f ? 0.6f / std::sqrt (sumSq) : 0.0f;
        const float invN = 1.0f / (float) n;

        for (int k = 0; k < kMaxP; ++k)
        {
            const float a1 = target[k] * norm;
            float a = amp[k];
            if (a < 1.0e-7f && a1 < 1.0e-7f) { amp[k] = 0.0f; continue; }

            const float da = (a1 - a) * invN;
            const float cr = std::cos (w[k]), ci = std::sin (w[k]);
            float gl, gr;
            const float pos = k == 0 ? 0.0f : ((k & 1) ? 1.0f : -1.0f) * c.width * std::min (1.0f, (float) k / 3.0f);
            panGains (pos, gl, gr);

            float x = re[k], y = im[k];
            for (int i = 0; i < n; ++i)
            {
                const float nx = x * cr - y * ci;
                y = x * ci + y * cr;
                x = nx;
                a += da;
                const float s = y * a;
                L[i] += s * gl;
                R[i] += s * gr;
            }
            const float m = 1.5f - 0.5f * (x * x + y * y);   // keep the rotator on the unit circle
            re[k] = x * m; im[k] = y * m;
            amp[k] = a1;
        }
    }

private:
    float re[kMaxP] {}, im[kMaxP] {}, amp[kMaxP] {};
};

//==============================================================================
/** Granular engine: Hann-windowed grains read from a sample, with position, size, spray and density. */
class GrainGen
{
public:
    static constexpr int kMaxG = 40;

    void start() noexcept
    {
        for (auto& g : grains) g.on = false;
        timer = 0.0f;
    }

    void render (float* L, float* R, int n, const SourceControl& c, FastRandom& rnd) noexcept
    {
        const SampleData* sd = c.sample;
        if (sd == nullptr || sd->data.size() < 256) return;

        const auto&  d      = sd->data;
        const double len    = (double) d.size();
        const float  col    = clamp01 (c.color);
        const float  glen   = (0.01f + col * col * 0.4f) * c.sampleRate;
        const int    overlap = std::clamp (c.unison, 1, 8);
        const float  interval = glen / (float) overlap;
        const double baseInc = (c.freq / sd->rootHz) * (sd->sampleRate / (double) c.sampleRate);
        const float  spray  = clamp01 (c.spread);
        const float  gain   = 2.0f / std::sqrt ((float) overlap);

        // schedule new grains in this block
        for (int i = 0; i < n; ++i)
        {
            timer -= 1.0f;
            if (timer <= 0.0f)
            {
                spawn (i, glen, baseInc, len, c, spray, rnd);
                timer += std::max (1.0f, interval * (1.0f + spray * rnd.bip() * 0.3f));
            }
        }

        for (auto& g : grains)
        {
            if (! g.on) continue;
            const float invLen = 1.0f / g.len;
            for (int i = g.delay; i < n; ++i)
            {
                if (g.age >= g.len) { g.on = false; break; }
                double p = g.pos;
                if (p >= len) p = std::fmod (p, len);
                else if (p < 0.0) p = std::fmod (p, len) + len;
                if (p >= len) p = 0.0;
                const int   i0 = (int) p;
                const int   i1 = (i0 + 1) < (int) len ? i0 + 1 : 0;
                const float fr = (float) (p - i0);
                const float s  = d[(size_t) i0] + (d[(size_t) i1] - d[(size_t) i0]) * fr;
                const float wv = std::sin (kPi * g.age * invLen);
                const float v  = s * wv * wv * gain;
                L[i] += v * g.gl;
                R[i] += v * g.gr;
                g.pos = p + g.inc;
                g.age += 1.0f;
            }
            g.delay = 0;
        }
    }

private:
    struct Grain { double pos = 0, inc = 1; float len = 1, age = 0, gl = 1, gr = 1; int delay = 0; bool on = false; };

    void spawn (int offset, float glen, double baseInc, double len, const SourceControl& c, float spray, FastRandom& rnd) noexcept
    {
        Grain* g = nullptr;
        for (auto& gg : grains) if (! gg.on) { g = &gg; break; }
        if (g == nullptr) return;

        double start = (double) clamp01 (c.timbre) * len + (double) (spray * rnd.bip() * 0.25f) * len;
        start = std::fmod (start, len);
        if (start < 0) start += len;

        g->on    = true;
        g->pos   = start;
        g->inc   = baseInc * (1.0 + (double) (spray * rnd.bip() * 0.01f)) * (c.reverse ? -1.0 : 1.0);
        g->len   = glen;
        g->age   = 0.0f;
        g->delay = offset;
        panGains (rnd.bip() * c.width, g->gl, g->gr);
    }

    Grain grains[kMaxG];
    float timer = 0.0f;
};

//==============================================================================
/** Spectral engine: noise-excited harmonic resonator bank (tonal <-> breathy). */
class SpecGen
{
public:
    static constexpr int kMaxB = 24;

    void start() noexcept
    {
        for (int b = 0; b < kMaxB; ++b) { y1[b] = y2[b] = 0.0; }
    }

    void render (float* L, float* R, int n, const SourceControl& c, FastRandom& rnd) noexcept
    {
        const int   B      = std::clamp (c.unison * 3, 3, kMaxB);
        const float tone   = clamp01 (c.timbre);
        const float Q      = 3.0f + tone * tone * 600.0f;
        const float tilt   = 2.2f - 2.0f * clamp01 (c.color);
        const float sp     = clamp01 (c.spread);
        const float Bs     = sp * sp * sp * 0.02f;
        const float nyq    = 0.45f * c.sampleRate;
        const float air    = (1.0f - tone) * (1.0f - tone) * 0.12f;

        float noise[kBlock], nL[kBlock], nR[kBlock];
        for (int i = 0; i < n; ++i) { noise[i] = rnd.bip(); nL[i] = rnd.bip(); nR[i] = rnd.bip(); }

        double b0[kMaxB], a1[kMaxB], a2[kMaxB];
        float amps[kMaxB];
        float sumSq = 0.0f;
        for (int b = 0; b < B; ++b)
        {
            const float kk = (float) (b + 1);
            const float f  = c.freq * kk * std::sqrt (1.0f + Bs * kk * kk);
            if (f >= nyq) { amps[b] = 0.0f; continue; }
            const double w  = 2.0 * juce::MathConstants<double>::pi * f / c.sampleRate;
            const double r  = std::exp (-juce::MathConstants<double>::pi * (f / Q) / c.sampleRate);
            a1[b] = -2.0 * r * std::cos (w);
            a2[b] = r * r;
            const double nf = (1.0 + a2[b]) / ((1.0 - a2[b]) * ((1.0 + a2[b]) * (1.0 + a2[b]) - a1[b] * a1[b]));
            amps[b] = std::pow (kk, -tilt);
            b0[b] = std::sqrt (3.0 / nf);
            sumSq += amps[b] * amps[b];
        }
        const float norm = sumSq > 1.0e-9f ? 0.35f / std::sqrt (sumSq) : 0.0f;

        for (int b = 0; b < B; ++b)
        {
            if (amps[b] <= 0.0f) continue;
            const double g = b0[b] * amps[b] * norm;
            float gl, gr;
            const float pos = b == 0 ? 0.0f : ((b & 1) ? 1.0f : -1.0f) * c.width * std::min (1.0f, (float) b / 3.0f);
            panGains (pos, gl, gr);
            double s1 = y1[b], s2 = y2[b];
            for (int i = 0; i < n; ++i)
            {
                const double y = g * noise[i] - a1[b] * s1 - a2[b] * s2;
                s2 = s1; s1 = y;
                L[i] += (float) y * gl;
                R[i] += (float) y * gr;
            }
            y1[b] = s1; y2[b] = s2;
        }

        if (air > 0.0005f)
            for (int i = 0; i < n; ++i) { L[i] += nL[i] * air; R[i] += nR[i] * air; }
    }

private:
    double y1[kMaxB] {}, y2[kMaxB] {};
};
//==============================================================================
/** Granular Sample engine: a playhead moves through the Start/End region at its own Speed (independent of pitch)
    and grains (Grain size, Spray, Density) are read around it. Loop or play once, forwards or reversed. */
class GranSampleGen
{
public:
    static constexpr int kMaxG = 40;

    void start() noexcept
    {
        for (auto& g : grains) g.on = false;
        timer = 0.0f; ph = 0.0; done = false; playhead = -1.0f;
    }
    float getPlayhead() const noexcept { return done ? -1.0f : playhead; }

    void render (float* L, float* R, int n, const SourceControl& c, FastRandom& rnd) noexcept
    {
        const SampleData* sd = c.sample;
        if (sd == nullptr || sd->data.size() < 256) return;

        const auto&  d   = sd->data;
        const double N   = (double) d.size();
        double a = (double) clamp01 (std::min (c.start, c.end)) * N;
        double b = (double) clamp01 (std::max (c.start, c.end)) * N;
        if (b - a < 64.0) { b = std::min (N, a + 64.0); a = b - 64.0; }
        const double len = b - a;

        const float  col      = clamp01 (c.color);
        const float  glen     = (0.01f + col * col * 0.4f) * c.sampleRate;
        const int    overlap  = std::clamp (c.unison, 1, 8);
        const float  interval = glen / (float) overlap;
        const double dir      = c.reverse ? -1.0 : 1.0;
        const double baseInc  = (c.freq / sd->rootHz) * (sd->sampleRate / (double) c.sampleRate) * dir;
        const double phInc    = std::max (0.0f, c.speed) * (sd->sampleRate / (double) c.sampleRate)
                              * (c.speedFollowsPitch ? (double) c.freq / sd->rootHz : 1.0);
        const float  spray    = clamp01 (c.spread);
        const float  gain     = 2.0f / std::sqrt ((float) overlap) * c.gainScale;

        if (c.loop && ph >= len) ph = std::fmod (ph, len);

        for (int i = 0; i < n && ! done; ++i)
        {
            timer -= 1.0f;
            if (timer <= 0.0f)
            {
                spawn (i, glen, baseInc, a, b, len, c, spray, rnd);
                timer += std::max (1.0f, interval * (1.0f + spray * rnd.bip() * 0.3f));
            }
            ph += phInc;
            if (ph >= len)
            {
                if (c.loop) ph -= len;
                else        done = true;     // one-shot: stop spawning, let the last grains ring out
            }
        }

        for (auto& g : grains)
        {
            if (! g.on) continue;
            const float invLen = 1.0f / g.len;
            for (int i = g.delay; i < n; ++i)
            {
                if (g.age >= g.len) { g.on = false; break; }
                double p = g.pos;
                if (p >= N) p = std::fmod (p, N);
                else if (p < 0.0) p = std::fmod (p, N) + N;
                if (p >= N) p = 0.0;
                const int   i0 = (int) p;
                const int   i1 = (i0 + 1) < (int) N ? i0 + 1 : 0;
                const float fr = (float) (p - i0);
                const float s  = d[(size_t) i0] + (d[(size_t) i1] - d[(size_t) i0]) * fr;
                const float wv = std::sin (kPi * g.age * invLen);
                const float v  = s * wv * wv * gain;
                L[i] += v * g.gl;
                R[i] += v * g.gr;
                g.pos = p + g.inc;
                g.age += 1.0f;
            }
            g.delay = 0;
        }

        const double v = std::min (ph, len);
        playhead = (float) ((c.reverse ? (b - v) : (a + v)) / N);
    }

private:
    struct Grain { double pos = 0, inc = 1; float len = 1, age = 0, gl = 1, gr = 1; int delay = 0; bool on = false; };

    void spawn (int offset, float glen, double baseInc, double a, double b, double len,
                const SourceControl& c, float spray, FastRandom& rnd) noexcept
    {
        Grain* g = nullptr;
        for (auto& gg : grains) if (! gg.on) { g = &gg; break; }
        if (g == nullptr) return;

        double v = ph + (double) (spray * rnd.bip() * 0.25f) * len;     // spray scatters grains around the playhead
        if (c.loop) { v = std::fmod (v, len); if (v < 0.0) v += len; }
        else        v = juce::jlimit (0.0, len - 1.0, v);

        g->on    = true;
        g->pos   = c.reverse ? (b - 1.0 - v) : (a + v);
        g->inc   = baseInc * (1.0 + (double) (spray * rnd.bip() * 0.01f));
        g->len   = glen;
        g->age   = 0.0f;
        g->delay = offset;
        panGains (rnd.bip() * c.width, g->gl, g->gr);
    }

    Grain grains[kMaxG];
    float timer = 0.0f;
    double ph = 0.0;
    bool done = false;
    float playhead = -1.0f;
};
//==============================================================================
/** Sampler engine: plays the region between Start and End once or looped (with crossfade), forwards or reversed. */
class SampleGen
{
public:
    void start() noexcept { pos = 0.0; age = 0; done = false; stretch.start(); }
    float getPlayhead() const noexcept { return done ? -1.0f : playhead; }

    void render (float* L, float* R, int n, const SourceControl& c, FastRandom& rnd) noexcept
    {
        if (! c.speedFollowsPitch)
        {
            // fixed speed: time-stretch with smooth grains so the pitch follows the keys but the speed doesn't
            SourceControl g = c;
            g.speed = 1.0f; g.speedFollowsPitch = false;
            g.color = 0.4f; g.unison = 4; g.spread = 0.0f; g.width = 0.0f; g.gainScale = 0.75f;
            stretch.render (L, R, n, g, rnd);
            playhead = stretch.getPlayhead();
            return;
        }

        const SampleData* sd = c.sample;
        if (sd == nullptr || sd->data.size() < 64 || done) return;

        const auto& d = sd->data;
        const double N = (double) d.size();
        double a = (double) clamp01 (std::min (c.start, c.end)) * N;
        double b = (double) clamp01 (std::max (c.start, c.end)) * N;
        if (b - a < 32.0) { b = std::min (N, a + 32.0); a = b - 32.0; }
        const double len = b - a;

        const double inc = (c.freq / sd->rootHz) * (sd->sampleRate / (double) c.sampleRate);
        const double xf  = c.loop ? std::min (len * 0.45, (0.002 + clamp01 (c.spread) * 0.25) * sd->sampleRate) : 0.0;
        const double endFade = std::min (len * 0.25, 0.003 * sd->sampleRate);   // de-click the end of a one-shot
        const int    inFade  = (int) (0.002 * c.sampleRate);                    // and the very start of a note

        auto readAt = [&] (double v) -> float     // v: offset into the region in playback direction (may be < 0)
        {
            const double idx = c.reverse ? (b - 1.0 - v) : (a + v);
            if (idx < 0.0 || idx > N - 1.0) return 0.0f;
            const int i1 = (int) idx;
            const float f = (float) (idx - i1);
            const int last = (int) N - 1;
            const float y0 = d[(size_t) std::max (0, i1 - 1)], y1 = d[(size_t) i1];
            const float y2 = d[(size_t) std::min (last, i1 + 1)], y3 = d[(size_t) std::min (last, i1 + 2)];
            const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + y1;
        };

        if (c.loop && pos >= len) pos = std::fmod (pos, len);

        for (int i = 0; i < n; ++i)
        {
            if (! c.loop && pos >= len) { done = true; break; }

            float s = readAt (pos);
            if (xf > 0.0 && pos > len - xf)
            {
                const float t = (float) ((pos - (len - xf)) / xf);
                s = s * (1.0f - t) + readAt (pos - len) * t;
            }
            else if (! c.loop && pos > len - endFade)
                s *= (float) ((len - pos) / endFade);
            if (age < inFade) s *= (float) age / (float) inFade;

            s *= 1.5f;
            L[i] += s;
            R[i] += s;
            ++age;
            pos += inc;
            if (c.loop && pos >= len) pos -= len;
        }
        playhead = (float) ((c.reverse ? (b - std::min (pos, len)) : (a + std::min (pos, len))) / N);
    }

private:
    double pos = 0.0;
    int age = 0;
    bool done = false;
    float playhead = -1.0f;
    GranSampleGen stretch;
};

}
