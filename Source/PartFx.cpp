#include "PartFx.h"

namespace dl
{
namespace { constexpr double kPi = 3.14159265358979; }

void PartFxBank::Biquad::lowShelf (double fs, double f, double dB)
{
    const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * f / fs, c = std::cos (w), s = std::sin (w);
    const double al = s / 2.0 * std::sqrt (2.0), sq = 2.0 * std::sqrt (A) * al;
    set (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
         (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
}
void PartFxBank::Biquad::highShelf (double fs, double f, double dB)
{
    const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * f / fs, c = std::cos (w), s = std::sin (w);
    const double al = s / 2.0 * std::sqrt (2.0), sq = 2.0 * std::sqrt (A) * al;
    set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
         (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
}
void PartFxBank::Biquad::peak (double fs, double f, double Q, double dB)
{
    const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * Q);
    set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
}
void PartFxBank::Biquad::lowpass (double fs, double f, double Q)
{
    const double w = 2.0 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * Q);
    set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
}
void PartFxBank::Biquad::highpass (double fs, double f, double Q)
{
    const double w = 2.0 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * Q);
    set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
}

bool PartFxBank::isNeutral (const PartFxSettings& s)
{
    for (int i = 0; i < kPartFxCore; ++i) if (std::abs (s.v[i]) > 0.01f) return false;
    return true;
}

void PartFxBank::prepare (double sampleRate)
{
    fs = sampleRate;
    dlySize = (int) (2.6 * fs) + 8;
    dlyL.assign ((size_t) dlySize, 0.f);
    dlyR.assign ((size_t) dlySize, 0.f);
    reverb.setSampleRate (fs);
    reset();
}

void PartFxBank::reset()
{
    for (auto& c : chains) c = Chain();
    std::fill (dlyL.begin(), dlyL.end(), 0.f);
    std::fill (dlyR.begin(), dlyR.end(), 0.f);
    dlyW = 0; dlySm = 0.f; dlpL = dlpR = 0.f;
    reverb.reset();
}

void PartFxBank::process (float* const* pL, float* const* pR, int n, const PartFxSettings* S, const bool* has,
                          float* outL, float* outR, double bpm)
{
    const float sr = (float) fs;
    for (int i = 0; i < n; ++i) { busL[i] = busR[i] = dbL[i] = dbR[i] = 0.f; }
    bool anyRev = false, anyDly = false;

    const float aF = 1.f - std::exp (-1.f / (0.001f * sr)),  rF = 1.f - std::exp (-1.f / (0.02f * sr));     // envolvente rapida
    const float aS = 1.f - std::exp (-1.f / (0.02f * sr)),   rS = 1.f - std::exp (-1.f / (0.15f * sr));     // envolvente lenta
    const float aC = 1.f - std::exp (-1.f / (0.005f * sr)),  rC = 1.f - std::exp (-1.f / (0.12f * sr));     // compresor

    for (int p = 0; p < kParts; ++p)
    {
        if (! has[p]) continue;
        float* L = pL[p];
        float* R = pR[p];
        const auto& s = S[p];
        Chain& c = chains[(size_t) p];

        if (isNeutral (s))
        {
            for (int i = 0; i < n; ++i) { outL[i] += L[i]; outR[i] += R[i]; }
            continue;
        }

        // coeficientes (solo se recalculan si cambia el ajuste; sin memoria dinamica)
        if (! c.init || s.v[pfLow] != c.last.v[pfLow])   for (auto& b : c.lo) b.lowShelf (fs, 100.0, s.v[pfLow]);
        if (! c.init || s.v[pfMid] != c.last.v[pfMid])   for (auto& b : c.mi) b.peak (fs, 1500.0, 0.8, s.v[pfMid]);
        if (! c.init || s.v[pfHigh] != c.last.v[pfHigh]) for (auto& b : c.hi) b.highShelf (fs, 8000.0, s.v[pfHigh]);
        if (! c.init || s.v[pfFilter] != c.last.v[pfFilter])
        {
            const float f = s.v[pfFilter];
            if (f < -0.02f)      { c.fmode = -1; for (auto& b : c.flt) b.lowpass (fs, juce::jlimit (60.0, 18000.0, 18000.0 * std::pow (0.0125, (double) -f)), 0.707); }
            else if (f > 0.02f)  { c.fmode = 1;  for (auto& b : c.flt) b.highpass (fs, juce::jlimit (20.0, 8000.0, 20.0 * std::pow (300.0, (double) f)), 0.707); }
            else c.fmode = 0;
        }
        c.last = s; c.init = true;

        const bool eqLo = std::abs (s.v[pfLow]) > 0.05f, eqMi = std::abs (s.v[pfMid]) > 0.05f, eqHi = std::abs (s.v[pfHigh]) > 0.05f;
        const float punch = s.v[pfPunch], sat = s.v[pfSat], comp = s.v[pfComp], rev = s.v[pfRev], dly = s.v[pfDly];
        const float drive = 1.f + sat * 8.f, satNorm = 1.f + 0.25f * (drive - 1.f);
        const float thr = juce::Decibels::decibelsToGain (-6.f - comp * 24.f), ratio = 2.f + comp * 6.f;
        const float makeup = juce::Decibels::decibelsToGain ((6.f + comp * 24.f) * (1.f - 1.f / ratio) * 0.5f);
        if (rev > 0.005f) anyRev = true;
        if (dly > 0.005f) anyDly = true;

        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            if (c.fmode != 0) { l = c.flt[0].run (l); r = c.flt[1].run (r); }
            if (eqLo) { l = c.lo[0].run (l); r = c.lo[1].run (r); }
            if (eqMi) { l = c.mi[0].run (l); r = c.mi[1].run (r); }
            if (eqHi) { l = c.hi[0].run (l); r = c.hi[1].run (r); }

            const float lvl = juce::jmax (std::abs (l), std::abs (r));
            if (std::abs (punch) > 0.01f)       // punch: realza (+) o suaviza (-) el ataque
            {
                c.envF += (lvl - c.envF) * (lvl > c.envF ? aF : rF);
                c.envS += (lvl - c.envS) * (lvl > c.envS ? aS : rS);
                const float shape = juce::jlimit (0.f, 3.f, c.envF / (c.envS + 1e-5f) - 1.f);
                const float g = juce::jlimit (0.25f, 4.f, 1.f + punch * shape * (punch > 0.f ? 1.4f : 0.5f));
                l *= g; r *= g;
            }
            if (sat > 0.005f)
            {
                l = std::tanh (l * drive) / drive * satNorm;
                r = std::tanh (r * drive) / drive * satNorm;
            }
            if (comp > 0.01f)
            {
                const float lv = juce::jmax (std::abs (l), std::abs (r));
                c.envC += (lv - c.envC) * (lv > c.envC ? aC : rC);
                const float target = c.envC > thr ? std::pow (thr / c.envC, 1.f - 1.f / ratio) : 1.f;
                c.gain += (target - c.gain) * 0.3f;
                l *= c.gain * makeup; r *= c.gain * makeup;
            }

            outL[i] += l; outR[i] += r;
            busL[i] += l * rev; busR[i] += r * rev;
            dbL[i] += l * dly;  dbR[i] += r * dly;
        }
    }

    if (anyRev)       // reverb compartida (solo la parte "mojada" de los envios)
    {
        juce::Reverb::Parameters rp;
        rp.roomSize = 0.6f; rp.damping = 0.55f; rp.width = 1.f; rp.freezeMode = 0.f;
        rp.wetLevel = 0.8f; rp.dryLevel = 0.f;
        reverb.setParameters (rp);
        reverb.processStereo (busL, busR, n);
        for (int i = 0; i < n; ++i) { outL[i] += busL[i]; outR[i] += busR[i]; }
    }
    if (anyDly)       // delay compartido (corchea con puntillo, ping-pong)
    {
        const float target = (float) (juce::jlimit (0.05, 2.4, 60.0 / juce::jmax (30.0, bpm) * 0.75) * fs);
        for (int i = 0; i < n; ++i)
        {
            dlySm += (target - dlySm) * 0.0005f;
            float rd = (float) dlyW - dlySm;
            if (rd < 0.f) rd += (float) dlySize;
            const int d0 = juce::jmin ((int) rd, dlySize - 1);
            const float df = rd - (float) d0;
            const int d1 = d0 + 1 >= dlySize ? 0 : d0 + 1;
            const float wl = dlyL[(size_t) d0] + df * (dlyL[(size_t) d1] - dlyL[(size_t) d0]);
            const float wr = dlyR[(size_t) d0] + df * (dlyR[(size_t) d1] - dlyR[(size_t) d0]);
            dlpL += 0.3f * (wl - dlpL);
            dlpR += 0.3f * (wr - dlpR);
            dlyL[(size_t) dlyW] = dbL[i] + dlpR * 0.35f;
            dlyR[(size_t) dlyW] = dbR[i] + dlpL * 0.35f;
            if (++dlyW >= dlySize) dlyW = 0;
            outL[i] += wl * 0.8f; outR[i] += wr * 0.8f;
        }
    }
}

//==============================================================================
// IA de cadenas de efectos: plantilla por parte + "caracter" del genero + correcciones segun el analisis del sample
SampleTraits analyzeTraits (const Sample* s)
{
    SampleTraits t;
    if (s == nullptr || s->frames < 256) return t;
    const int N = juce::jmin (s->frames, (int) (0.3 * s->rate));
    const float* a = s->buf.getReadPointer (0);
    const float* b = s->buf.getReadPointer (1);
    const float a1 = 1.f - std::exp (-6.2831853f * 150.f / (float) s->rate), a2 = 1.f - std::exp (-6.2831853f * 6000.f / (float) s->rate);
    float lp1 = 0.f, lp2 = 0.f;
    double eT = 0.0, eL = 0.0, eH = 0.0;
    for (int i = 0; i < N; ++i)
    {
        const float x = 0.5f * (a[i] + b[i]);
        lp1 += a1 * (x - lp1);
        lp2 += a2 * (x - lp2);
        eT += (double) x * x; eL += (double) lp1 * lp1; eH += (double) (x - lp2) * (x - lp2);
    }
    if (eT < 1e-9) return t;
    t.valid = true;
    t.lowRatio = (float) juce::jlimit (0.0, 1.0, eL / eT);
    t.highRatio = (float) juce::jlimit (0.0, 1.0, eH / eT);
    return t;
}

PartFxSettings generateChain (int genre, int part, const SampleTraits& t, int variation)
{
    //                                 low  mid  high comp  sat  filt  punch rev   dly
    static const float role[kParts][kPartFxN] = {
        /* KICK     */ {  2.f, -1.f, 1.f, .25f, .15f,  0.f, .20f, 0.f,  0.f  },
        /* SNARE    */ {  0.f, 1.5f, 2.f, .30f, .10f,  0.f, .30f, .12f, .05f },
        /* CLAP     */ { -2.f, 1.f,  2.f, .15f, .05f,  0.f, .10f, .20f, .08f },
        /* HI-HAT   */ { -3.f, 0.f, 1.5f, .10f, 0.f,  .25f, .10f, .05f, 0.f  },
        /* OPEN HAT */ { -3.f, 0.f,  1.f, .10f, 0.f,  .20f, 0.f,  .15f, .05f },
        /* TOM      */ {  2.f, 1.f,  0.f, .25f, .10f, 0.f,  .20f, .15f, 0.f  },
        /* CYMBAL   */ { -4.f, 0.f,  1.f, 0.f,  0.f,  .30f, 0.f,  .20f, 0.f  },
        /* PERC     */ { -2.f, 0.f,  1.f, .10f, 0.f,  .15f, 0.f,  .10f, .10f }
    };
    //                               bright punch drive squash space dirt
    static const float chr[kGenres][6] = {
        /* TRAP       */ {  .2f,  .6f, .3f, .3f, .1f,  0.f },
        /* INDIE ROCK */ {  .1f,  .3f, .1f, .1f, .4f,  .1f },
        /* POP        */ {  .5f,  .5f, 0.f, .5f, .2f, -.2f },
        /* ELECTRONIC */ {  .4f,  .6f, .3f, .6f, .3f,  0.f },
        /* R&B        */ {  0.f,  .1f, .1f, .2f, .5f,  0.f },
        /* FOLK       */ {  0.f, -.2f,-.2f,-.2f, .4f,  .1f },
        /* HIP-HOP    */ { -.1f,  .5f, .4f, .4f, .1f,  .3f },
        /* REGGAETON  */ {  .2f,  .6f, .3f, .4f, .1f,  0.f },
        /* DNB        */ {  .4f,  .6f, .4f, .5f, .1f,  .1f },
        /* LO-FI      */ { -.6f, -.1f, .4f, .2f, .4f,  .8f }
    };
    part = juce::jlimit (0, kParts - 1, part);
    genre = juce::jlimit (0, kGenres - 1, genre);
    PartFxSettings s;
    for (int i = 0; i < kPartFxN; ++i) s.v[i] = role[part][i];

    const float bright = chr[genre][0], punchC = chr[genre][1], drive = chr[genre][2], squash = chr[genre][3], space = chr[genre][4], dirt = chr[genre][5];
    const bool top = (part == HiHat || part == OpenHat || part == Cymbal);
    s.v[pfHigh]  += 3.f * bright * (top ? 1.f : 0.7f);
    s.v[pfPunch] += 0.4f * punchC * (top ? 0.4f : 1.f);
    s.v[pfComp]  += 0.25f * squash;
    s.v[pfSat]   += 0.3f * drive + 0.2f * juce::jmax (0.f, dirt);
    s.v[pfRev]   += part == Kick ? 0.f : 0.2f * space;
    s.v[pfDly]   += (part == Snare || part == Clap || part == Perc || part == Tom) ? 0.1f * space : 0.f;
    s.v[pfFilter] -= 0.28f * juce::jmax (0.f, dirt) * (part == Kick ? 0.3f : 1.f);       // lo-fi: apaga agudos

    if (t.valid)          // correcciones segun el sample real que cargo el usuario
    {
        if (part == Kick)  { if (t.lowRatio < 0.35f) s.v[pfLow] += 2.f; else if (t.lowRatio > 0.8f) s.v[pfLow] -= 1.5f; }
        else if (top)      { if (t.lowRatio > 0.05f) s.v[pfFilter] = juce::jmax (s.v[pfFilter], 0.3f); if (t.highRatio > 0.7f) s.v[pfHigh] -= 1.5f; }
        else               { if (t.highRatio < 0.05f) s.v[pfHigh] += 2.f; else if (t.highRatio > 0.45f) s.v[pfHigh] -= 2.f; }
    }
    if (variation > 0)    // otra version de la misma idea
    {
        juce::Random r (variation * 7919 + part * 31 + genre);
        for (int i = 0; i < kPartFxCore; ++i) s.v[i] += (r.nextFloat() - 0.5f) * (i <= pfHigh ? 2.f : 0.14f);
    }
    for (int i = 0; i < kPartFxN; ++i)
    {
        float lo, hi;
        partFxRange (i, lo, hi);
        s.v[i] = juce::jlimit (lo, hi, s.v[i]);
    }
    return s;
}
} // namespace dl
