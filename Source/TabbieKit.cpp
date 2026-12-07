#include "TabbieKit.h"
#include <cmath>

namespace dl
{
namespace
{
struct Rng { uint32_t s; explicit Rng (uint32_t x) : s (x * 2654435761u + 12345u) { if (! s) s = 1; }
             float n() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) * (2.f / 16777216.f) - 1.f; } };   // -1..1
struct OnePole { float a = 0.f, y = 0.f; void lp (double fc, double sr) { a = 1.f - std::exp (-6.2831853f * (float) (fc / sr)); }
                 float runLP (float x) { y += a * (x - y); return y; } float runHP (float x) { y += a * (x - y); return x - y; } };
inline float clampf (float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
}

std::shared_ptr<Sample> synthPartFromTraits (int part, const PartTraits& T, uint32_t seed, double sr)
{
    static const float defPitch[kParts] { 55.f, 190.f, 0.f, 0.f, 0.f, 120.f, 0.f, 800.f };
    static const float defDecay[kParts] { 260.f, 220.f, 180.f, 70.f, 380.f, 320.f, 900.f, 150.f };
    const bool known = T.hits >= 6.f;
    float pitch = known && T.pitchHz > 0.f ? T.pitchHz : defPitch[part];
    if (part == Kick)  pitch = clampf (pitch, 38.f, 110.f);
    if (part == Snare) pitch = clampf (pitch, 150.f, 260.f);
    if (part == Tom)   pitch = clampf (pitch, 80.f, 250.f);
    const float decayMs = known && T.decayMs > 8.f ? clampf (T.decayMs, 25.f, 1800.f) : defDecay[part];
    const float tau = decayMs * 0.001f / 2.3f;                 // 20 dB en decayMs
    const float noiseMix = known ? T.noiseMix : 0.5f;
    const float bright = known ? T.brightness : 0.6f;
    const float atk = clampf (known ? T.attackMs * 0.0005f : 0.0008f, 0.0004f, 0.012f);
    const float sat = known ? T.sat : 0.1f;

    const int n = (int) (sr * clampf (decayMs * 0.0034f, 0.12f, 2.6f));
    auto s = std::make_shared<Sample>();
    s->buf.setSize (2, n);
    s->rate = sr; s->frames = n;
    s->name = juce::String ("AI ") + partName (part);
    float* L = s->buf.getWritePointer (0);
    float* R = s->buf.getWritePointer (1);
    Rng rng (seed * 977u + (uint32_t) part * 131u + 5u);

    OnePole hp, lpN;
    hp.lp (part == HiHat || part == OpenHat || part == Cymbal ? 6500.0 + 2500.0 * bright : (part == Snare ? 1400.0 : 900.0), sr);
    lpN.lp (3500.0 + 9000.0 * bright, sr);
    double ph = 0.0, ph2 = 0.0;
    const float metal[6] { 3170.f, 4210.f, 5290.f, 6430.f, 7510.f, 8780.f };

    for (int i = 0; i < n; ++i)
    {
        const float t = (float) i / (float) sr;
        const float up = t < atk ? t / atk : 1.f;
        const float nz = rng.n();
        float x = 0.f;
        switch (part)
        {
            case Kick:
            {
                const float f = pitch * (1.f + 2.2f * std::exp (-t / 0.018f));
                ph += 6.2831853 * (double) f / sr;
                const float body = std::sin ((float) ph) * std::exp (-t / tau);
                const float click = lpN.runLP (hp.runHP (nz)) * std::exp (-t / 0.004f) * (0.15f + 0.35f * bright);
                x = body + click;
                break;
            }
            case Snare:
            {
                const float tone = std::sin (6.2831853f * pitch * t) * std::exp (-t / (tau * 0.55f)) * (0.9f - 0.5f * noiseMix);
                const float noise = lpN.runLP (hp.runHP (nz)) * std::exp (-t / tau) * (0.45f + 0.55f * noiseMix);
                x = tone + noise;
                break;
            }
            case Clap:
            {
                float burst = 0.f;
                for (int k = 0; k < 3; ++k) { const float tt = t - 0.011f * (float) k; if (tt >= 0.f) burst += std::exp (-tt / 0.004f); }
                x = lpN.runLP (hp.runHP (nz)) * (burst * 0.5f + std::exp (-t / tau) * 0.6f);
                break;
            }
            case HiHat: case OpenHat: case Cymbal:
            {
                float m = 0.f;
                for (float fm : metal) m += std::sin (6.2831853f * fm * (part == Cymbal ? 0.8f : 1.f) * t + fm);
                x = (lpN.runLP (hp.runHP (nz)) * 0.7f + m * 0.05f) * std::exp (-t / tau);
                break;
            }
            case Tom:
            {
                const float f = pitch * (1.f + 0.35f * std::exp (-t / 0.03f));
                ph += 6.2831853 * (double) f / sr;
                x = std::sin ((float) ph) * std::exp (-t / tau) + lpN.runLP (nz) * std::exp (-t / 0.01f) * 0.15f;
                break;
            }
            default:        // PERC
            {
                ph2 += 6.2831853 * (double) pitch / sr;
                x = std::sin ((float) ph2) * std::exp (-t / tau) * 0.7f + hp.runHP (nz) * std::exp (-t / (tau * 0.5f)) * 0.3f;
                break;
            }
        }
        x *= up;
        if (sat > 0.02f) x = std::tanh (x * (1.f + 3.f * sat)) / std::tanh (1.f + 3.f * sat);
        L[i] = x; R[i] = x;
    }
    // un poco de apertura estereo en los platillos
    if (part == HiHat || part == OpenHat || part == Cymbal) for (int i = 12; i < n; ++i) R[i] = L[i - 12];
    float pk = 1e-6f;
    for (int i = 0; i < n; ++i) pk = std::max (pk, std::max (std::fabs (L[i]), std::fabs (R[i])));
    const float g = 0.9f / pk;
    const int fade = std::min (n, (int) (0.004 * sr));           // salida suave
    for (int i = 0; i < n; ++i)
    {
        float k = g;
        if (i >= n - fade) k *= (float) (n - i) / (float) fade;
        L[i] *= k; R[i] *= k;
    }
    return s;
}
}
