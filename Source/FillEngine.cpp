#include "FillEngine.h"
#include <cmath>
#include <cstring>

namespace dl
{
namespace
{
struct Rng
{
    uint32_t s;
    explicit Rng (uint32_t seed) : s (seed * 2654435761u + 0x9E3779B9u) { if (s == 0) s = 1; next(); next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (float) (next() >> 8) * (1.f / 16777216.f); }
    int   i (int n) { return n <= 1 ? 0 : (int) (next() % (uint32_t) n); }
    float g() { float a = 0.f; for (int k = 0; k < 4; ++k) a += f(); return (a - 2.f) * 1.7320508f; }     // ~ N(0,1)
};

inline float c01 (float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }
inline int   clampi (int x, int lo, int hi) { return x < lo ? lo : (x > hi ? hi : x); }

// Punto de partida por genero: density, tom, cresc, synco, roll, crash.
// (reglas de baterista, NO sacadas de audios: los 7 audios recibidos no contienen una bateria que se pueda separar)
const float kPrior[kGenres][FillTraits::kN] =
{
    { 0.55f, 0.15f, 0.80f, 0.50f, 0.90f, 0.30f },   // TRAP        redobles de hat / caja que suben
    { 0.60f, 0.75f, 0.50f, 0.35f, 0.20f, 0.80f },   // INDIE ROCK  toms y platillo
    { 0.40f, 0.35f, 0.60f, 0.30f, 0.20f, 0.60f },   // POP
    { 0.55f, 0.25f, 0.85f, 0.40f, 0.60f, 0.70f },   // ELECTRONIC  build-up de caja
    { 0.35f, 0.35f, 0.40f, 0.60f, 0.10f, 0.30f },   // R&B         pocos golpes, contratiempos
    { 0.30f, 0.40f, 0.30f, 0.30f, 0.10f, 0.30f },   // FOLK
    { 0.45f, 0.25f, 0.50f, 0.55f, 0.40f, 0.20f },   // HIP-HOP
    { 0.45f, 0.40f, 0.50f, 0.50f, 0.20f, 0.40f },   // REGGAETON
    { 0.65f, 0.20f, 0.60f, 0.60f, 0.60f, 0.60f },   // DNB
    { 0.30f, 0.20f, 0.30f, 0.45f, 0.10f, 0.10f }    // LO-FI
};
}

//==============================================================================
std::vector<uint8_t> FillTaste::toBytes() const
{
    std::vector<uint8_t> b (8 + FillTraits::kN * 4);
    std::memcpy (b.data(), "FT01", 4);
    const int32_t v = votes;
    std::memcpy (b.data() + 4, &v, 4);
    std::memcpy (b.data() + 8, delta, sizeof (delta));
    return b;
}

bool FillTaste::fromBytes (const uint8_t* d, size_t n)
{
    if (d == nullptr || n != 8 + FillTraits::kN * 4 || std::memcmp (d, "FT01", 4) != 0) return false;
    int32_t v = 0;
    std::memcpy (&v, d + 4, 4);
    std::memcpy (delta, d + 8, sizeof (delta));
    for (auto& x : delta) if (! std::isfinite (x)) x = 0.f; else x = juce::jlimit (-0.45f, 0.45f, x);
    votes = juce::jlimit (0, 100000, (int) v);
    return true;
}

FillTraits effectiveTraits (int genre, const FillTaste& taste)
{
    FillTraits t;
    const int g = clampi (genre, 0, kGenres - 1);
    for (int i = 0; i < FillTraits::kN; ++i) t.v[i] = c01 (kPrior[g][i] + taste.delta[i]);
    return t;
}

int autoFillLength (double bpm)
{
    if (bpm >= 150.0) return 4;
    if (bpm >= 85.0)  return 8;
    return 16;
}

//==============================================================================
FillTraits measureFill (const Pattern& p, int start)
{
    FillTraits t;
    start = clampi (start, 0, kSteps - 1);
    const int len = kSteps - start;
    int active = 0, tomHits = 0, allHits = 0, odd = 0;
    float velAt[kSteps] {};
    int order[kSteps], m = 0;

    for (int s = start; s < kSteps; ++s)
    {
        int best = 0;
        bool any = false;
        for (int part : { (int) Snare, (int) Clap, (int) Tom, (int) HiHat, (int) OpenHat, (int) Perc })
            if (p.vel[part][s] > 0)
            {
                any = true; ++allHits; best = juce::jmax (best, (int) p.vel[part][s]);
                if (part == Tom) ++tomHits;
            }
        if (any) { ++active; if ((s - start) & 1) ++odd; velAt[s] = (float) best; order[m++] = s; }
    }

    t.v[ftDensity] = c01 ((float) active / (float) len);
    t.v[ftTom]     = allHits > 0 ? c01 ((float) tomHits / (float) allHits) : 0.f;
    if (m >= 2)
    {
        const int th = juce::jmax (1, m / 3);
        float e = 0.f, l = 0.f;
        for (int i = 0; i < th; ++i)     { e += velAt[order[i]];         l += velAt[order[m - 1 - i]]; }
        t.v[ftCresc] = c01 (0.5f + (l - e) / (float) th / 120.f);
    }
    else t.v[ftCresc] = 0.5f;
    t.v[ftSynco] = m > 0 ? c01 ((float) odd / (float) m) : 0.f;

    int run = 0;
    for (int part = 0; part < kParts; ++part)
    {
        if (part == Kick || part == Cymbal) continue;
        int cur = 0;
        for (int s = start; s < kSteps; ++s)
        {
            cur = p.vel[part][s] > 0 ? cur + 1 : 0;
            run = juce::jmax (run, cur);
        }
    }
    t.v[ftRoll]  = run >= 3 ? c01 ((float) run / (float) juce::jmin (len, 8)) : 0.f;
    t.v[ftCrash] = p.vel[Cymbal][0] > 0 ? 1.f : 0.f;
    return t;
}

//==============================================================================
void generateFills (const Pattern& base, int genre, double bpm, const bool* present, const FillTaste& taste,
                    int lenSteps, uint32_t seed, FillOption out[3])
{
    const int len = (lenSteps == 4 || lenSteps == 8 || lenSteps == 16) ? lenSteps : autoFillLength (bpm);
    const int start = kSteps - len;
    const FillTraits target = effectiveTraits (genre, taste);

    const float tempoF = bpm >= 160.0 ? 0.65f : (bpm >= 140.0 ? 0.80f : (bpm >= 120.0 ? 0.92f : (bpm < 80.0 ? 1.12f : 1.f)));
    const bool tomOK = present[Tom];
    const int  mainVoice = present[Snare] ? (int) Snare : (present[Clap] ? (int) Clap : (present[HiHat] ? (int) HiHat : -1));

    for (int opt = 0; opt < 3; ++opt)
    {
        FillOption& o = out[opt];
        o = FillOption();
        o.pat = base;
        o.start = start; o.len = len;
        o.name[0] = (char) ('A' + opt);
        if (mainVoice < 0 && ! tomOK) continue;                      // sin caja / toms / clap / hat no hay con que rematar

        Rng rng (seed * 31u + (uint32_t) opt * 7919u + (uint32_t) genre * 131u + 17u);
        FillTraits t = target;
        t.v[ftDensity] = c01 ((target.v[ftDensity] + ((float) opt - 1.f) * 0.22f) * tempoF);
        t.v[ftRoll]    = c01 (target.v[ftRoll] + (opt == 2 ? 0.15f : (opt == 0 ? -0.40f : 0.f)));     // la opcion simple nunca lleva redoble
        t.v[ftTom]     = c01 (target.v[ftTom]  + (opt == 1 ? 0.10f : 0.f));

        // 1) se limpia la zona (el bombo solo se conserva en el primer paso, para que el remate "despegue")
        for (int part = 0; part < kParts; ++part)
            for (int s = start; s < kSteps; ++s)
            {
                if (part == Kick && s == start) continue;
                o.pat.vel[part][s] = 0; o.pat.micro[part][s] = 0;
            }

        // 2) que pasos suenan: contratiempos segun synco, y casi siempre el final
        std::vector<float> w ((size_t) len);
        for (int s = 0; s < len; ++s)
            w[(size_t) s] = 0.35f + ((s & 1) ? t.v[ftSynco] * 0.55f : (1.f - t.v[ftSynco]) * 0.45f) + (s >= len - 2 ? 0.35f : 0.f);

        int n = clampi ((int) std::lround ((double) len * (double) t.v[ftDensity]), juce::jmin (2, len), len);
        std::vector<char> chosen ((size_t) len, 0);
        int rollLen = 0;
        if (t.v[ftRoll] > 0.55f && len >= 4)
        {
            rollLen = clampi ((int) std::lround ((double) len * (0.30 + 0.5 * (double) t.v[ftRoll])), 3, len);
            for (int s = len - rollLen; s < len; ++s) chosen[(size_t) s] = 1;
            n = juce::jmax (n, rollLen);
        }
        int have = 0;
        for (int s = 0; s < len; ++s) have += chosen[(size_t) s];
        if (len >= 4 && have == 0 && rng.f() < 0.6f) { chosen[(size_t) (len - 1)] = 1; have = 1; }
        for (int guard = 0; have < n && guard < 400; ++guard)
        {
            float tot = 0.f;
            for (int s = 0; s < len; ++s) if (! chosen[(size_t) s]) tot += w[(size_t) s];
            if (tot <= 0.f) break;
            float r = rng.f() * tot;
            for (int s = 0; s < len; ++s)
            {
                if (chosen[(size_t) s]) continue;
                r -= w[(size_t) s];
                if (r <= 0.f) { chosen[(size_t) s] = 1; ++have; break; }
            }
        }

        // 3) voz y fuerza de cada golpe (la fuerza mueve tambien el tono: ver DrumEngine)
        const float slope = (t.v[ftCresc] - 0.5f) * 2.f;
        const float vStart = 82.f - 38.f * slope, vEnd = 82.f + 38.f * slope;
        int m = 0, k = 0;
        for (int s = 0; s < len; ++s) m += chosen[(size_t) s];
        for (int s = 0; s < len; ++s)
        {
            if (! chosen[(size_t) s]) continue;
            const float pos = m > 1 ? (float) k / (float) (m - 1) : 1.f;
            const bool inRoll = rollLen > 0 && s >= len - rollLen;

            int voice = mainVoice;
            if (tomOK)
            {
                const float pTom = inRoll ? t.v[ftTom] * 0.5f : c01 (t.v[ftTom] * (0.55f + 0.9f * pos));
                if (mainVoice < 0 || rng.f() < pTom) voice = Tom;
            }
            float vel = vStart + (vEnd - vStart) * pos + rng.g() * 5.f;
            if (! inRoll && (s % 4) != 0 && rng.f() < 0.22f * (1.3f - t.v[ftDensity])) vel *= 0.5f;       // nota fantasma
            if (k == m - 1) vel += 14.f;                                                                    // acento final
            o.pat.vel[voice][start + s] = (uint8_t) clampi ((int) std::lround ((double) vel), 26, 127);
            o.pat.micro[voice][start + s] = (int8_t) clampi ((int) std::lround ((double) rng.g() * 1.2), -3, 3);
            ++k;
        }

        // 4) aterrizaje: platillo (y bombo) en el tiempo 1 del siguiente ciclo
        if (t.v[ftCrash] > 0.5f && present[Cymbal])
        {
            o.pat.vel[Cymbal][0] = (uint8_t) (108 + rng.i (15));
            if (present[Kick] && o.pat.vel[Kick][0] < 100) o.pat.vel[Kick][0] = 108;
        }

        o.traits = measureFill (o.pat, start);
        o.valid = true;
    }
}

void learnFill (FillTaste& taste, int genre, const FillTraits& measured, bool like)
{
    const FillTraits eff = effectiveTraits (genre, taste);
    for (int i = 0; i < FillTraits::kN; ++i)
    {
        const float err = measured.v[i] - eff.v[i];
        taste.delta[i] += like ? 0.35f * err : -0.18f * err;
        taste.delta[i] = juce::jlimit (-0.45f, 0.45f, taste.delta[i]);
    }
    ++taste.votes;
}

//==============================================================================
void humanizePattern (Pattern& p, float amount, double bpm, uint32_t seed)
{
    amount = c01 (amount);
    Rng rng (seed * 2246822519u + 99u);
    const double stepMs = 60000.0 / juce::jmax (30.0, bpm) / 4.0;
    const float velSd = 3.f + 13.f * amount;
    const float timeSd = 1.5f + 8.5f * amount;                    // ms

    for (int part = 0; part < kParts; ++part)
        for (int s = 0; s < kSteps; ++s)
        {
            const int v0 = p.vel[part][s];
            if (v0 == 0) continue;
            float v = (float) v0 + rng.g() * velSd * (part == HiHat || part == OpenHat ? 1.3f : 1.f);
            if ((s % 4) == 0) v += 3.f * amount;                  // los tiempos fuertes se acentuan un poco
            else if (s & 1)   v -= 6.f * amount;                  // las semicorcheas de contratiempo se aflojan
            p.vel[part][s] = (uint8_t) clampi ((int) std::lround ((double) v), 20, 127);

            float sd = timeSd * (part == Kick ? 0.5f : 1.f);      // el bombo es el mas firme
            float bias = part == Snare ? 1.5f * amount : 0.f;     // la caja un poquito atras del pulso
            const double ms = (double) (rng.g() * sd + bias);
            p.micro[part][s] = (int8_t) clampi ((int) std::lround (ms / stepMs * 24.0), -10, 10);
        }
}

Pattern applyFillTail (const Pattern& base, const Pattern& fill, int start)
{
    Pattern p = base;
    start = clampi (start, 0, kSteps);
    for (int part = 0; part < kParts; ++part)
        for (int s = start; s < kSteps; ++s) { p.vel[part][s] = fill.vel[part][s]; p.micro[part][s] = fill.micro[part][s]; }
    return p;
}
}
