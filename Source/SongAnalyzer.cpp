#include "SongAnalyzer.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <cstdio>

namespace dl
{
namespace
{
const double kPi = 3.14159265358979323846;

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    static Biquad bandpass (double fs, double f, double Q)
    {
        Biquad b; const double w = 2 * kPi * f / fs, al = std::sin (w) / (2 * Q), c = std::cos (w);
        b.set (al, 0, -al, 1 + al, -2 * c, 1 - al); return b;
    }
    static Biquad highpass (double fs, double f, double Q)
    {
        Biquad b; const double w = 2 * kPi * f / fs, al = std::sin (w) / (2 * Q), c = std::cos (w);
        b.set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); return b;
    }
};

void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2 * kPi / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1, 0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= wl;
            }
        }
    }
}

// retiene el pico unos ms: una onda grave rectificada "tiembla" cada pocos ms y cada temblor parecia un golpe
void holdMax (std::vector<float>& v, int w)
{
    std::vector<float> o (v.size());
    for (size_t i = 0; i < v.size(); ++i)
    {
        float m = v[i];
        for (int k = 1; k < w && (size_t) k <= i; ++k) m = std::max (m, v[i - (size_t) k]);
        o[i] = m;
    }
    v.swap (o);
}

template <class T> T clampv (T x, T lo, T hi) { return x < lo ? lo : (x > hi ? hi : x); }
float c01 (float x) { return clampv (x, 0.f, 1.f); }
float toDb (float x) { return 20.f * std::log10 (std::max (x, 1e-9f)); }
float median (std::vector<float> v) { if (v.empty()) return 0.f; std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end()); return v[v.size() / 2]; }
float percentile (std::vector<float> v, float p) { if (v.empty()) return 0.f; const size_t k = (size_t) ((float) (v.size() - 1) * p); std::nth_element (v.begin(), v.begin() + (long) k, v.end()); return v[k]; }
float stddev (const std::vector<float>& v) { if (v.size() < 2) return 0.f; double m = 0; for (float x : v) m += x; m /= (double) v.size(); double s = 0; for (float x : v) s += (x - m) * (x - m); return (float) std::sqrt (s / (double) v.size()); }

enum Band { bK = 0, bB, bN, bH, nBands };

struct Ev
{
    int t = 0, tPeak = 0;                 // ms
    float s[nBands] {};                   // fuerza por banda (relativa al percentil 95 de esa banda)
    float peak = 0.f, levelDb = -90.f, attack = 0.f, decay = 0.f;
    bool censored = false;
    int part = -1;
    long step = 0; float dt = 0.f; bool onGrid = false;
};

// Reglas de clasificacion por perfil de bandas (K grave, B cuerpo 150-400 Hz, N ruido de caja, H platillos) y duracion.
// Un evento puede ser DOS partes a la vez (caja + hat, bombo + hat): `second` devuelve la segunda o -1.
int classify (const Ev& e, int& second)
{
    second = -1;
    const float K = e.s[bK], B = e.s[bB], N = e.s[bN], H = e.s[bH];
    if (K + B + N + H < 0.6f) return -1;                              // golpe demasiado debil: cola o ruido
    if (K >= 0.4f && K >= 0.4f * N)                                   // bombo (el chasquido del ataque se permite)
    {
        if (H >= 0.8f && N < H) second = HiHat;
        return Kick;
    }
    if (B >= 0.6f && N >= 0.8f)                                       // caja: cuerpo + ruido
    {
        if (H >= 1.4f * N && H >= 1.5f) second = HiHat;
        return Snare;
    }
    if (B >= 0.6f && N < 0.5f * B && K < 0.4f) return Tom;           // tono grave-medio sin ruido
    if (H >= 0.5f && B < 0.45f)                                       // platillos: por duracion
    {
        if (e.decay > 450.f && N > 0.2f * H) return Cymbal;
        return e.decay > 150.f ? (int) OpenHat : (int) HiHat;
    }
    if (N >= 0.5f && B < 0.45f) return Clap;                          // ruido medio sin cuerpo
    return Perc;
}

// perfil "neutro" (dB relativo, grave / medio / agudo) de cada parte, para estimar cuanto EQ se aplico
const float kNeutral[kParts][3] = { { 0.f, -14.f, -26.f }, { -8.f, 0.f, -8.f }, { -22.f, 0.f, -6.f }, { -40.f, -22.f, 0.f },
                                    { -40.f, -20.f, 0.f }, { -2.f, -6.f, -24.f }, { -40.f, -18.f, 0.f }, { -14.f, 0.f, -10.f } };
const float kTypAttack[kParts] { 4.f, 2.f, 3.f, 1.5f, 2.f, 3.f, 3.f, 2.f };
const float kTypDecay[kParts]  { 260.f, 220.f, 180.f, 70.f, 380.f, 320.f, 900.f, 150.f };
}

//==============================================================================
SongAnalysis analyzeSong (const SongSource& src, AnalysisControl* ctl)
{
    SongAnalysis R;
    auto prog = [&] (float p, int stage) { if (ctl) { ctl->progress.store (p); ctl->stage.store (stage); } };
    auto cancelled = [&] { return ctl != nullptr && ctl->cancel.load(); };

    const double sr = src.sampleRate;
    if (! src.read || sr < 8000.0 || (double) src.length < sr * 8.0) { R.error = "too short"; return R; }
    const int64_t N = std::min<int64_t> (src.length, (int64_t) (sr * 600.0));       // maximo 10 minutos
    R.seconds = (double) N / sr;
    const int nMs = (int) ((double) N * 1000.0 / sr) + 4;

    //------------------------------------------------------------------ 1) envolventes de 1 ms por banda
    std::vector<float> env[nBands];
    for (auto& e : env) e.assign ((size_t) nMs, 0.f);
    std::vector<float> full ((size_t) nMs, 0.f), sumsq ((size_t) nMs, 0.f);

    Biquad fk[2] = { Biquad::bandpass (sr, 65.0, 1.4), Biquad::bandpass (sr, 65.0, 1.4) };
    Biquad fb[2] = { Biquad::bandpass (sr, 210.0, 1.1), Biquad::bandpass (sr, 210.0, 1.1) };
    Biquad fn[2] = { Biquad::bandpass (sr, 3200.0, 0.6), Biquad::bandpass (sr, 3200.0, 0.6) };
    const double hatHz = sr > 30000.0 ? 7000.0 : 4500.0;
    Biquad fh[2] = { Biquad::highpass (sr, hatHz, 0.707), Biquad::highpass (sr, hatHz, 0.707) };

    std::vector<float> mono (8192), side (8192);
    double midE = 0.0, sideE = 0.0;
    const double msPerSample = 1000.0 / sr;
    for (int64_t pos = 0; pos < N; pos += 8192)
    {
        if (cancelled()) { R.error = "cancelled"; return R; }
        const int n = (int) std::min<int64_t> (8192, N - pos);
        if (! src.read (pos, n, mono.data(), side.data())) { R.error = "read error"; return R; }
        for (int i = 0; i < n; ++i)
        {
            const double x = (double) mono[(size_t) i];
            const int ms = (int) ((double) (pos + i) * msPerSample);
            const float ax = (float) std::fabs (x);
            full[(size_t) ms] = std::max (full[(size_t) ms], ax);
            sumsq[(size_t) ms] += (float) (x * x);
            midE += x * x; sideE += (double) side[(size_t) i] * (double) side[(size_t) i];
            const double yk = fk[1].run (fk[0].run (x)), yb = fb[1].run (fb[0].run (x)), yn = fn[1].run (fn[0].run (x)), yh = fh[1].run (fh[0].run (x));
            env[bK][(size_t) ms] = std::max (env[bK][(size_t) ms], (float) std::fabs (yk));
            env[bB][(size_t) ms] = std::max (env[bB][(size_t) ms], (float) std::fabs (yb));
            env[bN][(size_t) ms] = std::max (env[bN][(size_t) ms], (float) std::fabs (yn));
            env[bH][(size_t) ms] = std::max (env[bH][(size_t) ms], (float) std::fabs (yh));
        }
        prog (0.45f * (float) pos / (float) N, 0);
    }

    holdMax (env[bK], 18);          // el grave tarda mas en cerrar un ciclo
    holdMax (env[bB], 9);
    holdMax (full, 10);

    //------------------------------------------------------------------ 2) golpes por banda
    prog (0.46f, 1);
    float p95[nBands];
    for (int b = 0; b < nBands; ++b) p95[b] = std::max (percentile (env[b], 0.95f), 1e-6f);
    const float fullP95 = std::max (percentile (full, 0.95f), 1e-6f);

    struct Raw { int t; int b; float s; };
    std::vector<Raw> raws;
    for (int b = 0; b < nBands; ++b)
    {
        const auto& e = env[b];
        int lastIdx = -1;
        for (int t = 41; t < nMs - 5; ++t)
        {
            const float x = e[(size_t) t];
            if (x < 0.10f * p95[b]) continue;
            bool lm = true;
            for (int k = 1; k <= 3 && lm; ++k) if (e[(size_t) (t - k)] >= x || e[(size_t) (t + k)] > x) lm = false;
            if (! lm) continue;
            float base = x;
            for (int k = 6; k <= 40; ++k) base = std::min (base, e[(size_t) (t - k)]);
            if (x < 3.0f * std::max (base, 0.03f * p95[b])) continue;
            const float s = x / p95[b];
            if (lastIdx >= 0 && t - raws[(size_t) lastIdx].t < 35)
            {
                if (s > raws[(size_t) lastIdx].s * 1.5f) raws[(size_t) lastIdx] = { t, b, s };
                continue;
            }
            raws.push_back ({ t, b, s });
            lastIdx = (int) raws.size() - 1;
        }
        prog (0.46f + 0.04f * (float) (b + 1) / (float) nBands, 1);
    }
    for (auto& r : raws) if (r.b == bK) r.t = std::max (0, r.t - 30);      // compensa el retardo del filtro grave (65 Hz) y de la retencion
    std::sort (raws.begin(), raws.end(), [] (const Raw& a, const Raw& b) { return a.t < b.t; });

    // se juntan los golpes de varias bandas que ocurren casi a la vez (<= 18 ms) en un solo evento
    std::vector<Ev> evs;
    for (size_t i = 0; i < raws.size();)
    {
        Ev e;
        const int t0 = raws[i].t;
        size_t j = i;
        float maxS = 0.f;
        for (; j < raws.size() && raws[j].t - t0 <= 18; ++j) { e.s[raws[j].b] = std::max (e.s[raws[j].b], raws[j].s); maxS = std::max (maxS, raws[j].s); }
        e.t = t0;
        for (size_t k = i; k < j; ++k) if (raws[k].s >= 0.25f * maxS) { e.t = raws[k].t; break; }
        evs.push_back (e);
        i = j;
    }
    if (evs.size() < 16) { R.error = "no hits"; return R; }

    // ataque, duracion y nivel sobre la envolvente de banda completa
    std::vector<Ev> extra;
    for (size_t i = 0; i < evs.size(); ++i)
    {
        Ev& e = evs[i];
        const int t0 = std::max (41, e.t - 2), t1 = std::min (nMs - 3, e.t + 25);
        int pk = t0;
        for (int t = t0; t <= t1; ++t) if (full[(size_t) t] > full[(size_t) pk]) pk = t;
        e.tPeak = pk; e.peak = full[(size_t) pk];
        float base = e.peak;
        for (int k = 6; k <= 40; ++k) base = std::min (base, full[(size_t) std::max (0, e.t - k)]);
        const float exc = std::max (e.peak - base, 1e-6f);
        int a10 = pk;
        while (a10 > pk - 30 && a10 > 0 && full[(size_t) a10] > base + 0.1f * exc) --a10;
        int a90 = a10;
        while (a90 < pk && full[(size_t) a90] < base + 0.9f * exc) ++a90;
        e.attack = (float) std::max (1, a90 - a10);
        const int nextT = i + 1 < evs.size() ? evs[i + 1].t : nMs;
        const int lim = std::min ({ pk + 1500, nMs - 1, nextT });
        int d = pk;
        while (d < lim && full[(size_t) d] > base + 0.1f * exc) ++d;
        e.decay = (float) (d - pk);
        e.censored = (d >= nextT - 1) && nextT - pk < 1500;
        e.levelDb = toDb (e.peak);
        int sec = -1;
        e.part = classify (e, sec);
        if (sec >= 0) { Ev c = e; c.part = sec; extra.push_back (c); }
    }
    for (auto& c : extra) evs.push_back (c);
    std::sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.t < b.t; });
    R.eventsTotal = (int) evs.size();
#ifdef ANALYZER_DEBUG
    for (size_t i = 0; i < evs.size() && i < 400; ++i) std::printf ("EV t=%6d K=%.2f B=%.2f N=%.2f H=%.2f dec=%4.0f -> %d\n", evs[i].t, evs[i].s[0], evs[i].s[1], evs[i].s[2], evs[i].s[3], evs[i].decay, evs[i].part);
#endif

    //------------------------------------------------------------------ 3) tempo, rejilla de semicorcheas, compas
    prog (0.52f, 2);
    std::vector<double> et, ew;
    double wSum = 0.0;
    for (auto& e : evs)
    {
        const double w = std::min (3.0, (double) (e.s[0] + e.s[1] + e.s[2] + e.s[3]));
        et.push_back ((double) e.t / 1000.0); ew.push_back (w); wSum += w;
    }
    auto comb = [&] (double hz, double* arg)      // |suma de w*e^(-i 2pi hz t)| / suma de w
    {
        double re = 0, im = 0;
        for (size_t i = 0; i < et.size(); ++i) { const double a = 2 * kPi * hz * et[i]; re += ew[i] * std::cos (a); im -= ew[i] * std::sin (a); }
        if (arg) *arg = std::atan2 (im, re);
        return std::sqrt (re * re + im * im) / wSum;
    };
    double bestBpm = 100.0, bestScore = -1.0;
    for (double bpm = 60.0; bpm <= 190.0; bpm += 0.5)
    {
        const double f = bpm / 60.0;
        const double sc = comb (f, nullptr) + 0.5 * comb (2 * f, nullptr);
        if (sc > bestScore) { bestScore = sc; bestBpm = bpm; }
    }
    if (bestBpm >= 140.0 && bestBpm / 2.0 >= 70.0)         // evita elegir el doble de tempo
    {
        const double f = bestBpm / 120.0;
        if (comb (f, nullptr) + 0.5 * comb (2 * f, nullptr) >= 0.85 * bestScore) bestBpm /= 2.0;
    }
    double fineBpm = bestBpm, fineScore = -1.0, fineArg = 0.0;
    for (double bpm = bestBpm * 0.985; bpm <= bestBpm * 1.015; bpm += 0.05)
    {
        double arg = 0;
        const double sc = comb (bpm / 60.0 * 4.0, &arg);
        if (sc > fineScore) { fineScore = sc; fineBpm = bpm; fineArg = arg; }
    }
    R.bpm = fineBpm;
    const double stepSec = 60.0 / fineBpm / 4.0;
    const double t0 = std::fmod (std::fmod (-fineArg / (2 * kPi * (fineBpm / 60.0 * 4.0)), stepSec) + stepSec, stepSec);

    for (auto& e : evs)
    {
        const double x = ((double) e.t / 1000.0 - t0) / stepSec;
        e.step = std::lround (x);
        e.dt = (float) ((x - (double) e.step) * stepSec);
        e.onGrid = std::fabs (x - (double) e.step) <= 0.35;
    }
    // en que paso empieza el compas: el bombo cae en el 1 y la caja en el 3 y el 4 del compas
    auto mod = [] (long a, long m) { return ((a % m) + m) % m; };
    int bestOff = 0; double bestOffScore = -1.0;
    for (int o = 0; o < 16; ++o)
    {
        double sc = 0;
        for (auto& e : evs)
        {
            if (! e.onGrid) continue;
            const long m = mod (e.step - o, 16);
            if (e.part == Kick)  sc += (m == 0 ? 1.0 : (m == 8 ? 0.5 : 0.0)) * (double) e.s[bK];
            if (e.part == Snare) sc += ((m == 4 || m == 12) ? 0.7 : 0.0) * (double) e.s[bN];
        }
        if (sc > bestOffScore) { bestOffScore = sc; bestOff = o; }
    }

    //------------------------------------------------------------------ 4) patron mas repetido y remates
    prog (0.62f, 3);
    std::vector<float> lv[kParts];
    for (auto& e : evs) if (e.part >= 0) lv[e.part].push_back (e.levelDb);
    float p90[kParts];
    for (int p = 0; p < kParts; ++p) p90[p] = percentile (lv[p], 0.90f);

    long maxStep = 0;
    for (auto& e : evs) maxStep = std::max (maxStep, e.step - bestOff);
    const int nWin = (int) (maxStep / kSteps) + 2;
    struct Win { uint8_t vel[kParts][kSteps] {}; int8_t micro[kParts][kSteps] {}; int count = 0; };
    std::vector<Win> wins ((size_t) nWin);
    int hist[2][kSteps] {};                    // bombo y caja por paso del patron
    for (auto& e : evs)
    {
        if (e.part < 0 || ! e.onGrid || e.step - bestOff < 0) continue;
        const long rel = e.step - bestOff;
        const size_t w = (size_t) (rel / kSteps);
        const int s = (int) (rel % kSteps);
        const int v = clampv ((int) std::lround (127.0 - 3.4 * (double) (p90[e.part] - e.levelDb)), 22, 127);
        const int m = clampv ((int) std::lround ((double) e.dt / stepSec * 24.0), -10, 10);
        if (v > wins[w].vel[e.part][s]) { wins[w].vel[e.part][s] = (uint8_t) v; wins[w].micro[e.part][s] = (int8_t) m; }
        ++wins[w].count;
        if (e.part == Kick) ++hist[0][s]; else if (e.part == Snare) ++hist[1][s];
    }
    std::vector<size_t> used;
    for (size_t w = 0; w < wins.size(); ++w) if (wins[w].count >= 6) used.push_back (w);
    R.windows = (int) used.size();
    if (used.empty()) { R.error = "no pattern"; return R; }

    Pattern groove;
    const float need = used.size() == 1 ? 1.f : 0.45f * (float) used.size();
    double sumVel = 0; int nHit = 0;
    for (int p = 0; p < kParts; ++p)
        for (int s = 0; s < kSteps; ++s)
        {
            int cnt = 0, vs = 0, ms = 0;
            for (size_t w : used) if (wins[w].vel[p][s]) { ++cnt; vs += wins[w].vel[p][s]; ms += wins[w].micro[p][s]; }
            if ((float) cnt >= need) { groove.vel[p][s] = (uint8_t) (vs / cnt); groove.micro[p][s] = (int8_t) (ms / cnt); sumVel += vs / cnt; ++nHit; }
        }
    {   // swing: cuanto se retrasan las semicorcheas impares
        double odd = 0, even = 0; int no = 0, ne = 0;
        for (int p = 0; p < kParts; ++p) for (int s = 0; s < kSteps; ++s) if (groove.vel[p][s]) { if (s & 1) { odd += groove.micro[p][s]; ++no; } else { even += groove.micro[p][s]; ++ne; } }
        const double d = (no ? odd / no : 0.0) - (ne ? even / ne : 0.0);
        R.swing = (float) clampv (d * 0.1263, 0.0, 1.0);
        if (R.swing > 0.05f) for (int p = 0; p < kParts; ++p) for (int s = 1; s < kSteps; s += 2) if (groove.vel[p][s]) groove.micro[p][s] = (int8_t) clampv ((int) groove.micro[p][s] - (int) std::lround (d), -10, 10);
    }
    R.groove = groove; R.groove.swing = R.swing;
    R.density = (float) nHit / (float) (kSteps * kParts);
    R.avgVel = nHit ? (float) (sumVel / nHit) : 0.f;

    // remates: ventanas que, al final de la frase, tienen golpes de caja / toms / clap que el groove no tiene
    struct Cand { size_t w; float score; int cut; };
    std::vector<Cand> cands;
    for (size_t w : used)
    {
        if (used.size() < 3) break;
        float late = 0.f, early = 0.f, snareLike = 0.f;
        int firstDiff = kSteps;
        for (int p = 0; p < kParts; ++p)
            for (int s = 0; s < kSteps; ++s)
            {
                const bool has = wins[w].vel[p][s] > 0, exp = groove.vel[p][s] > 0;
                if (has && ! exp) { if (s >= 16) { late += 1.f; firstDiff = std::min (firstDiff, s); if (p == Snare || p == Tom || p == Clap) snareLike += 1.f; } else early += 1.f; }
                else if (! has && exp && s < 16) early += 0.5f;
            }
        if (late >= 3.f && late >= 1.8f * early + 1.f && snareLike >= 0.5f * late)
            cands.push_back ({ w, late, clampv ((firstDiff / 4) * 4, 16, 28) });
    }
    std::sort (cands.begin(), cands.end(), [] (const Cand& a, const Cand& b) { return a.score > b.score; });
    for (auto& c : cands)
    {
        if (R.nFills >= 3) break;
        Pattern f = groove;
        for (int p = 0; p < kParts; ++p) for (int s = c.cut; s < kSteps; ++s) { f.vel[p][s] = wins[c.w].vel[p][s]; f.micro[p][s] = wins[c.w].micro[p][s]; }
        bool distinct = true;
        for (int k = 0; k < R.nFills; ++k)
        {
            int dif = 0;
            for (int p = 0; p < kParts; ++p) for (int s = 16; s < kSteps; ++s) dif += (f.vel[p][s] > 0) != (R.fills[k].vel[p][s] > 0);
            if (dif < 4) distinct = false;
        }
        if (! distinct) continue;
        R.fills[R.nFills] = f; R.fills[R.nFills].swing = R.swing; R.fillStart[R.nFills] = c.cut; ++R.nFills;
    }
    R.fillsDetected = R.nFills;

    // cuanto se parece a una bateria
    {
        int nGrid = 0, nCl = 0;
        std::vector<float> dtk, dts;
        int cls[3] = { 0, 0, 0 };
        for (auto& e : evs)
            if (e.part == Kick || e.part == Snare || e.part == HiHat)
            {
                ++nCl; if (e.onGrid && std::fabs (e.dt) <= 0.025f) ++nGrid;
                if (e.part == Kick) { ++cls[0]; if (e.onGrid) dtk.push_back (e.dt * 1000.f); }
                else if (e.part == Snare) { ++cls[1]; if (e.onGrid) dts.push_back (e.dt * 1000.f); }
                else ++cls[2];
            }
        const float fit = nCl ? (float) nGrid / (float) nCl : 0.f;
        const float fitN = c01 ((fit - 0.4f) / 0.5f);
        float sep = 0.f;
        if (cls[0] >= 8 && cls[1] >= 8)
        {
            double mk = 0, ms = 0; for (int s = 0; s < kSteps; ++s) { mk += hist[0][s]; ms += hist[1][s]; } mk /= kSteps; ms /= kSteps;
            double sxy = 0, sxx = 0, syy = 0;
            for (int s = 0; s < kSteps; ++s) { const double a = hist[0][s] - mk, b = hist[1][s] - ms; sxy += a * b; sxx += a * a; syy += b * b; }
            const double corr = (sxx > 0 && syy > 0) ? sxy / std::sqrt (sxx * syy) : 1.0;
            sep = c01 ((float) (1.0 - std::max (0.0, corr)));
        }
        float rep = 0.f;
        {
            int tot = 0; double acc = 0;
            for (size_t w : used)
            {
                int inter = 0, uni = 0;
                for (int p : { (int) Kick, (int) Snare, (int) HiHat })
                    for (int s = 0; s < kSteps; ++s) { const bool a = wins[w].vel[p][s] > 0, b = groove.vel[p][s] > 0; inter += a && b; uni += a || b; }
                if (uni) { acc += (double) inter / uni; ++tot; }
            }
            rep = tot ? (float) (acc / tot) : 0.f;
        }
        const float classFactor = (cls[0] >= 16 && cls[1] >= 16 && cls[2] >= 16) ? 1.f : 0.6f;
        R.drumEvidence = c01 (classFactor * (0.30f * fitN + 0.30f * sep + 0.40f * c01 (rep * 1.5f)));
        auto sd = [] (const std::vector<float>& v) { return stddev (v); };
        R.humanMs = 0.5f * (sd (dtk) + sd (dts));
    }

    //------------------------------------------------------------------ 5) como suena cada parte
    prog (0.78f, 4);
    const int FN = 2048;
    std::vector<std::complex<double>> buf ((size_t) FN);
    std::vector<float> win ((size_t) FN);
    for (int i = 0; i < FN; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.f * (float) kPi * (float) i / (float) FN);
    std::vector<float> tmp ((size_t) FN);
    const double binHz = sr / FN;
    std::vector<std::vector<double>> spec ((size_t) kParts, std::vector<double> ((size_t) FN / 2 + 1, 0.0));
    int specN[kParts] {};

    for (int p = 0; p < kParts; ++p)
    {
        std::vector<size_t> idx;
        for (size_t i = 0; i < evs.size(); ++i) if (evs[i].part == p) idx.push_back (i);
        if (idx.size() < 3) continue;
        const size_t take = std::min<size_t> (idx.size(), 40);
        for (size_t k = 0; k < take; ++k)
        {
            if (cancelled()) { R.error = "cancelled"; return R; }
            const Ev& e = evs[idx[k * idx.size() / take]];
            const int64_t pos = std::max<int64_t> (0, (int64_t) ((double) e.t * 0.001 * sr) - (int64_t) (0.003 * sr));
            if (pos + FN > N) continue;
            if (! src.read (pos, FN, tmp.data(), nullptr)) continue;
            for (int i = 0; i < FN; ++i) buf[(size_t) i] = (double) (tmp[(size_t) i] * win[(size_t) i]);
            fft (buf);
            for (int i = 0; i <= FN / 2; ++i) spec[(size_t) p][(size_t) i] += std::norm (buf[(size_t) i]);
            ++specN[p];
        }
        prog (0.78f + 0.2f * (float) (p + 1) / (float) kParts, 4);
    }

    {   // en una bateria real el bombo, la caja y el hat tienen espectros muy distintos; en una mezcla completa suenan todos igual
        const double top = std::min (16000.0, sr * 0.45);
        auto shape = [&] (int p, double* out)
        {
            double mean = 0.0;
            for (int b = 0; b < 12; ++b)
            {
                const double lo = 40.0 * std::pow (top / 40.0, b / 12.0), hi = 40.0 * std::pow (top / 40.0, (b + 1) / 12.0);
                double a = 0; int n = 0;
                for (int i = 1; i <= FN / 2; ++i) { const double f = i * binHz; if (f >= lo && f < hi) { a += spec[(size_t) p][(size_t) i]; ++n; } }
                out[b] = n ? 10.0 * std::log10 (a / n + 1e-18) : -180.0; mean += out[b];
            }
            mean /= 12.0;
            for (int b = 0; b < 12; ++b) out[b] -= mean;
        };
        double sh[3][12]; const int cp[3] = { Kick, Snare, HiHat };
        bool okc[3];
        for (int c = 0; c < 3; ++c) { okc[c] = specN[cp[c]] >= 2; if (okc[c]) shape (cp[c], sh[c]); }
        double acc = 0; int cnt = 0;
        for (int a = 0; a < 3; ++a) for (int b = a + 1; b < 3; ++b)
            if (okc[a] && okc[b]) { double d = 0; for (int k = 0; k < 12; ++k) d += std::fabs (sh[a][k] - sh[b][k]); acc += d / 12.0; ++cnt; }
        R.classDistinct = cnt ? c01 ((float) ((acc / cnt - 3.0) / 9.0)) : 0.f;
        R.drumEvidence = c01 (R.drumEvidence * (0.25f + 0.75f * R.classDistinct));
    }

    for (int p = 0; p < kParts; ++p)
    {
        PartTraits& T = R.part[p];
        std::vector<float> att, dec, decAll;
        for (auto& e : evs) if (e.part == p) { att.push_back (e.attack); decAll.push_back (e.decay); if (! e.censored) dec.push_back (e.decay); }
        T.hits = (float) att.size();
        if (att.size() < 3) continue;
        T.attackMs = median (att);
        T.decayMs = median (dec.size() >= 5 ? dec : decAll);
        T.levelDb = median (lv[p]);
        T.comp = clampv (1.f - stddev (lv[p]) / 8.f, 0.f, 1.f) * 0.85f;

        if (specN[p] < 2) continue;
        auto& S = spec[(size_t) p];
        auto bandDb = [&] (double lo, double hi)
        {
            double a = 0; int n = 0;
            for (int i = 1; i <= FN / 2; ++i) { const double f = i * binHz; if (f >= lo && f < hi) { a += S[(size_t) i]; ++n; } }
            return n ? 10.0 * std::log10 (a / n + 1e-18) : -200.0;
        };
        const double hiTop = std::min (16000.0, sr * 0.45);
        double d[3] = { bandDb (30, 200), bandDb (200, 3000), bandDb (3000, hiTop) };
        const double mx = std::max ({ d[0], d[1], d[2] });
        const float* nt = kNeutral[p];
        const float nmax = std::max ({ nt[0], nt[1], nt[2] });
        float dev[3];
        for (int i = 0; i < 3; ++i) dev[i] = (float) (d[i] - mx) - (nt[i] - nmax);
        T.lowDb = clampv (dev[0] * 0.5f, -6.f, 6.f); T.midDb = clampv (dev[1] * 0.5f, -6.f, 6.f); T.highDb = clampv (dev[2] * 0.5f, -6.f, 6.f);
        T.sat = clampv (0.35f * T.comp + 0.65f * std::max (0.f, dev[2]) / 20.f, 0.f, 0.6f);

        double pl = 0, ph = 0;
        if (p == Kick) { pl = 35; ph = 150; } else if (p == Tom) { pl = 70; ph = 320; } else if (p == Snare) { pl = 120; ph = 400; }
        if (ph > 0) { double best = 0; for (int i = 1; i <= FN / 2; ++i) { const double f = i * binHz; if (f >= pl && f <= ph && S[(size_t) i] > best) { best = S[(size_t) i]; T.pitchHz = (float) f; } } }
        double cs = 0, ws = 0, lg = 0; int ng = 0;
        for (int i = 1; i <= FN / 2; ++i)
        {
            const double f = i * binHz;
            if (f >= 100 && f <= hiTop) { cs += f * S[(size_t) i]; ws += S[(size_t) i]; }
            if (f >= 150 && f <= 8000) { lg += std::log (S[(size_t) i] + 1e-18); ++ng; }
        }
        const double cen = ws > 0 ? cs / ws : 300.0;
        T.brightness = c01 ((float) (std::log2 (cen / 300.0) / std::log2 (8000.0 / 300.0)));
        double am = 0; for (int i = 1; i <= FN / 2; ++i) { const double f = i * binHz; if (f >= 150 && f <= 8000) am += S[(size_t) i]; }
        const double flat = ng ? std::exp (lg / ng) / (am / ng + 1e-18) : 0.0;
        T.noiseMix = c01 ((float) std::sqrt (std::max (0.0, flat)) * 1.6f);
    }

    //------------------------------------------------------------------ 6) efectos y mezcla
    {
        std::vector<float> rv;
        for (auto& e : evs) if ((e.part == Snare || e.part == Clap || e.part == Tom) && ! e.censored) rv.push_back (e.decay);
        R.reverb = rv.size() >= 5 ? c01 ((median (rv) - 180.f) / 700.f) * 0.7f : 0.f;

        // delay: un eco claro a 2, 3, 4 o 6 pasos despues de la caja, que no aparece en un desfase "sin sentido" (2.5 pasos)
        std::vector<float> echo, base;
        const int stepMs = (int) std::lround (stepSec * 1000.0);
        for (auto& e : evs)
        {
            if (e.part != Snare && e.part != Clap) continue;
            float best = 0.f;
            for (int k : { 2, 3, 4, 6 })
            {
                const int tk = e.tPeak + k * stepMs;
                if (tk + 8 >= nMs) continue;
                float mxv = 0.f; for (int u = -6; u <= 6; ++u) mxv = std::max (mxv, full[(size_t) (tk + u)]);
                best = std::max (best, mxv / std::max (e.peak, 1e-6f));
            }
            const int tb = e.tPeak + (int) (2.5 * stepMs);
            if (tb + 8 < nMs) { float mxv = 0.f; for (int u = -6; u <= 6; ++u) mxv = std::max (mxv, full[(size_t) (tb + u)]); base.push_back (mxv / std::max (e.peak, 1e-6f)); }
            echo.push_back (best);
        }
        R.delay = echo.size() >= 8 ? c01 ((median (echo) - median (base) - 0.05f) * 2.5f) * 0.5f : 0.f;

        const float cK = R.part[Kick].comp, cS = R.part[Snare].comp;
        R.busComp = clampv (0.5f * (cK + cS) * 0.9f, 0.1f, 0.8f);
        R.busSat = clampv (0.5f * (R.part[Kick].sat + R.part[Snare].sat), 0.f, 0.5f);
        R.width = clampv (0.5f + (float) std::sqrt (sideE / std::max (midE, 1e-12)) * 2.2f, 0.3f, 1.4f);
        double ss = 0; for (float x : sumsq) ss += x;
        R.loudDb = (float) (10.0 * std::log10 (ss / std::max (1.0, (double) N) + 1e-12));
    }

    R.ok = true;
    prog (1.f, 5);
    (void) fullP95;
    return R;
}

//==============================================================================
PartFxSettings traitsToPartFx (int part, const PartTraits& t, const SongAnalysis& a)
{
    PartFxSettings s;
    if (t.hits < 6.f) return s;                               // parte que no se pudo entender: sin cambios
    static const float revShare[kParts] { 0.f, 1.f, 1.f, 0.15f, 0.4f, 0.9f, 0.3f, 0.6f };
    static const float dlyShare[kParts] { 0.f, 0.8f, 0.5f, 0.3f, 0.2f, 0.2f, 0.f, 0.4f };
    s.v[pfLow] = clampv (t.lowDb, -6.f, 6.f);
    s.v[pfMid] = clampv (t.midDb, -6.f, 6.f);
    s.v[pfHigh] = clampv (t.highDb, -6.f, 6.f);
    s.v[pfComp] = t.comp;
    s.v[pfSat] = t.sat;
    s.v[pfFilter] = t.brightness < 0.12f ? -0.35f : 0.f;
    s.v[pfPunch] = clampv ((4.f - t.attackMs) / 8.f, -0.4f, 0.5f);
    s.v[pfRev] = c01 (a.reverb * revShare[part]);
    s.v[pfDly] = c01 (a.delay * dlyShare[part]);
    // ataque y duracion: se comparan con lo tipico de esa parte y se aplican al sample del usuario
    const float r = std::max (0.2f, t.attackMs) / kTypAttack[part];
    s.v[pfAttack] = clampv (0.8f * std::log (r) / std::log (20.f), -1.f, 1.f);
    const float cut = std::max (60.f, t.decayMs * 1.6f);
    s.v[pfLength] = (cut >= 800.f || t.decayMs <= 0.f) ? 0.f : clampv (1.f - std::pow ((cut - 60.f) / 740.f, 2.f / 3.f), 0.f, 1.f);
    if (t.decayMs >= 0.8f * kTypDecay[part]) s.v[pfLength] = 0.f;      // si dura lo normal, no se recorta
    return s;
}

MasterSettings traitsToMaster (const SongAnalysis& a)
{
    MasterSettings m;
    m.v[mComp] = c01 (a.busComp);
    m.v[mSat] = c01 (a.busSat);
    m.v[mWidth] = clampv (a.width, 0.3f, 1.4f);
    m.v[mVerb] = c01 (a.reverb * 0.5f);
    m.v[mDelay] = c01 (a.delay * 0.5f);
    m.v[mLoud] = clampv ((a.loudDb + 30.f) / 20.f, 0.2f, 0.8f);
    return m;
}
}
