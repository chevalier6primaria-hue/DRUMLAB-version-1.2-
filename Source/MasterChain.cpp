#include "MasterChain.h"

namespace dl
{
namespace
{
constexpr double kPi = 3.14159265358979;
}

void MasterChain::Biquad::lowShelf (double fs, double f, double dB)
{
    const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * f / fs, c = std::cos (w), s = std::sin (w);
    const double al = s / 2.0 * std::sqrt (2.0), sq = 2.0 * std::sqrt (A) * al;
    set (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
         (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
}
void MasterChain::Biquad::highShelf (double fs, double f, double dB)
{
    const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * f / fs, c = std::cos (w), s = std::sin (w);
    const double al = s / 2.0 * std::sqrt (2.0), sq = 2.0 * std::sqrt (A) * al;
    set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
         (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
}
void MasterChain::Biquad::peak (double fs, double f, double Q, double dB)
{
    const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * Q);
    set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
}

void MasterChain::prepare (double sampleRate)
{
    fs = sampleRate;
    dlySize = (int) (2.6 * fs) + 8;
    dlyL.assign ((size_t) dlySize, 0.f);
    dlyR.assign ((size_t) dlySize, 0.f);
    reverb.setSampleRate (fs);
    reset();
}

void MasterChain::reset()
{
    for (int c = 0; c < 2; ++c) { lo[c] = Biquad(); mi[c] = Biquad(); hi[c] = Biquad(); }
    lastLo = lastMi = lastHi = 999.f;
    env = 0.f; gainSm = 1.f; limG = 1.f; widthSm = 1.f; loudSm = 1.f;
    std::fill (dlyL.begin(), dlyL.end(), 0.f);
    std::fill (dlyR.begin(), dlyR.end(), 0.f);
    dlyW = 0; dlySm = 0.f; dlpL = dlpR = 0.f;
    reverb.reset();
}

void MasterChain::process (float* L, float* R, int n, const MasterSettings& s, double bpm)
{
    if (n <= 0 || dlySize == 0) return;
    const float sr = (float) fs;

    // EQ (los coeficientes solo se recalculan si cambian; sin memoria dinamica)
    if (s.v[mLow] != lastLo)  { for (auto& b : lo) b.lowShelf (fs, 120.0, s.v[mLow]);  lastLo = s.v[mLow]; }
    if (s.v[mMid] != lastMi)  { for (auto& b : mi) b.peak (fs, 1500.0, 0.8, s.v[mMid]); lastMi = s.v[mMid]; }
    if (s.v[mHigh] != lastHi) { for (auto& b : hi) b.highShelf (fs, 8000.0, s.v[mHigh]); lastHi = s.v[mHigh]; }

    // compresor
    const float comp = s.v[mComp];
    const float thr = -8.f - comp * 22.f;
    const float ratio = 1.5f + comp * 3.5f;
    const float makeup = juce::Decibels::decibelsToGain (-thr * (1.f - 1.f / ratio) * 0.45f);
    const float atkMs = 2.f + s.v[mPunch] * 38.f;
    const float atkC = 1.f - std::exp (-1.f / (atkMs * 0.001f * sr));
    const float relC = 1.f - std::exp (-1.f / (0.12f * sr));
    const bool compOn = comp > 0.01f;

    const float drive = 1.f + s.v[mSat] * 3.5f;
    const float satMix = s.v[mSat] > 0.005f ? 1.f : 0.f;
    const float delayTarget = (float) (juce::jlimit (0.05, 2.4, 60.0 / juce::jmax (30.0, bpm) * 0.75) * fs);
    const float dWet = s.v[mDelay] * 0.35f;
    const float widthT = s.v[mWidth];

    for (int i = 0; i < n; ++i)
    {
        float l = L[i], r = R[i];
        l = hi[0].run (mi[0].run (lo[0].run (l)));
        r = hi[1].run (mi[1].run (lo[1].run (r)));

        if (compOn)
        {
            const float lvl = juce::jmax (std::abs (l), std::abs (r));
            env += (lvl - env) * (lvl > env ? atkC : relC);
            const float db = juce::Decibels::gainToDecibels (env, -100.f);
            const float over = db - thr;
            const float g = over > 0.f ? juce::Decibels::decibelsToGain (-over * (1.f - 1.f / ratio)) : 1.f;
            gainSm += (g - gainSm) * 0.3f;
            l *= gainSm * makeup; r *= gainSm * makeup;
        }

        if (satMix > 0.f)
        {
            l = std::tanh (l * drive) / drive * (1.f + 0.2f * (drive - 1.f));
            r = std::tanh (r * drive) / drive * (1.f + 0.2f * (drive - 1.f));
        }

        widthSm += (widthT - widthSm) * 0.002f;
        const float m = 0.5f * (l + r), sd = 0.5f * (l - r) * widthSm;
        l = m + sd; r = m - sd;

        // delay ping-pong (corchea con puntillo al tempo)
        dlySm += (delayTarget - dlySm) * 0.0005f;
        float rd = (float) dlyW - dlySm;
        if (rd < 0.f) rd += (float) dlySize;
        const int d0 = juce::jmin ((int) rd, dlySize - 1);
        const float df = rd - (float) d0;
        int d1 = d0 + 1; if (d1 >= dlySize) d1 = 0;
        const float wl = dlyL[(size_t) d0] + df * (dlyL[(size_t) d1] - dlyL[(size_t) d0]);
        const float wr = dlyR[(size_t) d0] + df * (dlyR[(size_t) d1] - dlyR[(size_t) d0]);
        dlpL += 0.3f * (wl - dlpL);
        dlpR += 0.3f * (wr - dlpR);
        dlyL[(size_t) dlyW] = l + dlpR * 0.35f;
        dlyR[(size_t) dlyW] = r + dlpL * 0.35f;
        if (++dlyW >= dlySize) dlyW = 0;
        l += wl * dWet; r += wr * dWet;

        L[i] = l; R[i] = r;
    }

    // reverb
    juce::Reverb::Parameters rp;
    rp.roomSize = 0.6f; rp.damping = 0.55f; rp.width = 1.f; rp.freezeMode = 0.f;
    rp.wetLevel = s.v[mVerb] * 0.35f;
    rp.dryLevel = 1.f;
    reverb.setParameters (rp);
    reverb.processStereo (L, R, n);

    // limitador (loudness + salida)
    const float pre = (1.f + s.v[mLoud] * 2.f) * juce::Decibels::decibelsToGain (s.v[mOut]);
    const float limRel = 1.f - std::exp (-1.f / (0.08f * sr));
    const float ceiling = 0.97f;
    for (int i = 0; i < n; ++i)
    {
        loudSm += (pre - loudSm) * 0.01f;
        float l = L[i] * loudSm, r = R[i] * loudSm;
        const float pk = juce::jmax (std::abs (l), std::abs (r));
        const float target = pk > ceiling ? ceiling / pk : 1.f;
        if (target < limG) limG = target; else limG += (1.f - limG) * limRel;
        L[i] = juce::jlimit (-ceiling, ceiling, l * limG);
        R[i] = juce::jlimit (-ceiling, ceiling, r * limG);
    }
}
} // namespace dl
