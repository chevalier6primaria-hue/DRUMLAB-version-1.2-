#include "KitSynth.h"

namespace dl
{
namespace
{
constexpr float kTwoPi = 6.2831853f;

struct Rng
{
    uint32_t s;
    explicit Rng (uint32_t x) : s (x != 0 ? x : 1u) {}
    float bi() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (int32_t) s * (1.f / 2147483648.f); }
    float uni() { return bi() * 0.5f + 0.5f; }
};

struct LP
{
    float z = 0.f;
    float run (float x, float a) { z += a * (x - z); return z; }
};
inline float coef (float hz, double sr) { return 1.f - std::exp (-kTwoPi * hz / (float) sr); }

std::shared_ptr<Sample> make (double sr, float seconds)
{
    auto s = std::make_shared<Sample>();
    s->frames = juce::jmax (64, (int) (seconds * (float) sr));
    s->buf.setSize (2, s->frames);
    s->buf.clear();
    s->rate = sr;
    return s;
}

void finish (Sample& s, float peak, const char* name)
{
    float* d = s.buf.getWritePointer (0);
    float mx = 1e-6f;
    for (int i = 0; i < s.frames; ++i) mx = juce::jmax (mx, std::abs (d[i]));
    const float g = peak / mx;
    const int fade = juce::jmin (s.frames, (int) (0.004 * s.rate));
    for (int i = 0; i < s.frames; ++i)
    {
        float v = d[i] * g;
        if (i >= s.frames - fade) v *= (float) (s.frames - 1 - i) / (float) fade;
        d[i] = v;
    }
    s.buf.copyFrom (1, 0, s.buf, 0, 0, s.frames);
    s.name = name;
}
} // namespace

int genreKitStyle (int g)
{
    static const int m[kGenres] { 0, 1, 2, 2, 0, 1, 3, 2, 2, 3 };   // trap, indie, pop, electronic, r&b, folk, hip-hop, reggaeton, dnb, lofi
    return m[juce::jlimit (0, kGenres - 1, g)];
}
const char* kitStyleName (int style)
{
    static const char* n[4] { "808 TRAP", "ACOUSTIC", "ELECTRO", "DUSTY LOFI" };
    return n[juce::jlimit (0, 3, style)];
}

std::shared_ptr<Sample> synthPart (int part, int style, uint32_t seed, double sr)
{
    style = juce::jlimit (0, 3, style);
    Rng r (seed * 2654435761u + (uint32_t) part * 97u + 13u);
    const float fs = (float) sr;
    const bool lofi = (style == 3);

    switch (part)
    {
        case Kick:
        {
            static const float F0[4] { 150.f, 160.f, 190.f, 120.f }, F1[4] { 45.f, 62.f, 52.f, 55.f };
            static const float TP[4] { 0.05f, 0.03f, 0.035f, 0.045f }, TA[4] { 0.75f, 0.28f, 0.38f, 0.45f };
            static const float DR[4] { 2.6f, 1.2f, 1.8f, 1.6f }, CK[4] { 0.08f, 0.35f, 0.18f, 0.12f };
            const float f1 = F1[style] * (1.f + 0.12f * r.bi()), ta = TA[style] * (1.f + 0.15f * r.bi());
            auto s = make (sr, juce::jmin (1.8f, ta * 5.f + 0.1f));
            float* d = s->buf.getWritePointer (0);
            float ph = 0.f; LP lp;
            for (int i = 0; i < s->frames; ++i)
            {
                const float t = (float) i / fs;
                const float f = f1 + (F0[style] - f1) * std::exp (-t / TP[style]);
                ph += kTwoPi * f / fs;
                float v = std::sin (ph) * std::exp (-t / ta);
                v = std::tanh (DR[style] * v) / DR[style] * 1.6f;
                v += r.bi() * std::exp (-t / 0.003f) * CK[style];
                d[i] = lofi ? lp.run (v, coef (2800.f, sr)) : v;
            }
            finish (*s, 0.95f, "Synth Kick");
            return s;
        }
        case Snare:
        {
            static const float TN[4] { 0.14f, 0.20f, 0.16f, 0.17f };
            const float f = 180.f * (1.f + 0.1f * r.bi()), tn = TN[style] * (1.f + 0.15f * r.bi());
            auto s = make (sr, tn * 6.f + 0.1f);
            float* d = s->buf.getWritePointer (0);
            LP hp, lp;
            for (int i = 0; i < s->frames; ++i)
            {
                const float t = (float) i / fs;
                const float tone = (std::sin (kTwoPi * f * t) + 0.5f * std::sin (kTwoPi * f * 1.8f * t)) * std::exp (-t / 0.09f) * 0.6f;
                float n = r.bi();
                n -= hp.run (n, coef (1500.f, sr));
                float v = tone + n * std::exp (-t / tn) * (lofi ? 0.8f : 1.f);
                d[i] = lofi ? lp.run (v, coef (4500.f, sr)) : v;
            }
            finish (*s, 0.9f, "Synth Snare");
            return s;
        }
        case Clap:
        {
            auto s = make (sr, 0.6f);
            float* d = s->buf.getWritePointer (0);
            LP lp, hp;
            const float t0[4] { 0.f, 0.011f + 0.002f * r.bi(), 0.022f + 0.002f * r.bi(), 0.033f + 0.002f * r.bi() };
            for (int i = 0; i < s->frames; ++i)
            {
                const float t = (float) i / fs;
                float env = 0.f;
                for (int b = 0; b < 4; ++b)
                    if (t >= t0[b]) env += std::exp (-(t - t0[b]) / (b == 3 ? 0.11f : 0.006f)) * (b == 3 ? 1.f : 0.8f);
                float n = lp.run (r.bi(), coef (5000.f, sr));
                n -= hp.run (n, coef (900.f, sr));
                d[i] = n * env;
            }
            finish (*s, 0.9f, "Synth Clap");
            return s;
        }
        case HiHat: case OpenHat: case Cymbal:
        {
            static const float freqs[6] { 263.f, 400.f, 421.f, 474.f, 587.f, 845.f };
            const bool open = (part == OpenHat), cym = (part == Cymbal);
            static const float TC[4] { 0.025f, 0.04f, 0.03f, 0.045f }, TO[4] { 0.22f, 0.30f, 0.25f, 0.30f };
            const float tau = cym ? (style == 1 ? 1.2f : 0.9f) : (open ? TO[style] : TC[style]) * (1.f + 0.15f * r.bi());
            auto s = make (sr, cym ? 3.5f : (open ? 1.0f : 0.2f));
            float* d = s->buf.getWritePointer (0);
            const float mult = cym ? 1.4f : 2.0f;
            float ph[6] {};
            LP h1, h2;
            const float hpHz = cym ? 4000.f : 6500.f;
            for (int i = 0; i < s->frames; ++i)
            {
                const float t = (float) i / fs;
                float metal = 0.f;
                for (int k = 0; k < 6; ++k)
                {
                    ph[k] += freqs[k] * mult * (1.f + 0.02f * (float) k) / fs;
                    if (ph[k] >= 1.f) ph[k] -= 1.f;
                    metal += ph[k] < 0.5f ? 1.f : -1.f;
                }
                float x = 0.6f * metal * 0.16f + 0.4f * r.bi();
                x -= h1.run (x, coef (hpHz, sr));
                x -= h2.run (x, coef (hpHz, sr));
                const float atk = cym ? juce::jmin (1.f, t / 0.003f) : 1.f;
                d[i] = x * std::exp (-t / tau) * atk;
            }
            finish (*s, cym ? 0.7f : 0.8f, cym ? "Synth Cymbal" : (open ? "Synth Open Hat" : "Synth Hi-Hat"));
            return s;
        }
        case Tom:
        {
            const float f1 = (style == 1 ? 110.f : 100.f) * (1.f + 0.1f * r.bi());
            auto s = make (sr, 0.9f);
            float* d = s->buf.getWritePointer (0);
            float ph = 0.f;
            for (int i = 0; i < s->frames; ++i)
            {
                const float t = (float) i / fs;
                ph += kTwoPi * (f1 + f1 * 0.6f * std::exp (-t / 0.04f)) / fs;
                d[i] = std::sin (ph) * std::exp (-t / 0.3f) + r.bi() * std::exp (-t / 0.004f) * 0.15f;
            }
            finish (*s, 0.9f, "Synth Tom");
            return s;
        }
        default:   // Perc: shaker / pandereta
        {
            auto s = make (sr, 0.4f);
            float* d = s->buf.getWritePointer (0);
            LP hp;
            for (int i = 0; i < s->frames; ++i)
            {
                const float t = (float) i / fs;
                float n = r.bi();
                n -= hp.run (n, coef (4000.f, sr));
                const float env = juce::jmin (1.f, t / 0.01f) * std::exp (-t / 0.07f) + 0.5f * std::exp (-(t - 0.09f) * (t > 0.09f ? 1.f : 0.f) / 0.05f) * (t > 0.09f ? 1.f : 0.f);
                d[i] = n * env;
            }
            finish (*s, 0.6f, "Synth Perc");
            return s;
        }
    }
}
} // namespace dl
