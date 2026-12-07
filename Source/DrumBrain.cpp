#include "DrumBrain.h"
#include "LearnedGrooves.h"

namespace dl
{
namespace
{
// Patrones semilla (1 compas, 16 pasos). Orden: Kick, Snare, Clap, HiHat, OpenHat, Tom, Cymbal, Perc.
// 'X' acento, 'x' normal, 'g' fantasma, '.' silencio.
const char* kSeeds[kGenres][kParts] = {
    /* TRAP       */ { "x..x....x.x.....", "........x.......", "........x.......", "x.x.x.x.x.x.xxxx", "..............x.", "................", "x...............", "................" },
    /* INDIE ROCK */ { "x.....x.x.......", "....x.......x...", "................", "x.x.x.x.x.x.x.x.", "..............x.", "................", "x...............", "................" },
    /* POP        */ { "x.......x.x.....", "....x.......x...", "....x.......x...", "x.x.x.x.x.x.x.x.", "..............x.", "................", "x...............", "g.g.g.g.g.g.g.g." },
    /* ELECTRONIC */ { "x...x...x...x...", "................", "....x.......x...", "g.x.g.x.g.x.g.x.", "......x.......x.", "................", "x...............", "g.g.g.g.g.g.g.g." },
    /* R&B        */ { "x.....x...x.....", "....x..g..g.x...", "....x.......x...", "x.xgx.xgx.xgx.xg", "..............x.", "................", "x...............", "................" },
    /* FOLK       */ { "x.......x.......", "....g.......g...", "................", "g.g.g.g.g.g.g.g.", "................", "..............x.", "................", "....x.......x..." },
    /* HIP-HOP    */ { "x.x.......x.....", "....x.......x...", "................", "x.x.x.x.x.x.x.x.", ".....x..........", "................", "................", "................" },
    /* REGGAETON  */ { "x...x...x...x...", "...x..x....x..x.", "................", "x.x.x.x.x.x.x.x.", "..............x.", "................", "x...............", "..x...x...x...x." },
    /* DNB        */ { "x.........x.....", "....x.......x...", "................", "x.x.x.x.x.x.x.x.", "..............x.", "................", "x...............", "................" },
    /* LO-FI      */ { "x......x..x.....", "....x.......x..g", "................", "x.xgx.xgx.xgx.xg", "................", "................", "................", "......x.......x." }
};
// indie rock / folk / lo-fi: el analisis de las canciones midio tiempo recto (sin swing marcado)
const float kGenreSwing[kGenres] { 0.f, 0.03f, 0.f, 0.f, 0.35f, 0.05f, 0.4f, 0.f, 0.f, 0.25f };

inline float sigmoid (float x) { return 1.f / (1.f + std::exp (-x)); }
}

DrumBrain::~DrumBrain() { pool.removeAllJobs (true, 10000); }

//==============================================================================
void DrumBrain::makeInput (int genre, int style, const float* noise, float* x)
{
    for (int i = 0; i < kIn; ++i) x[i] = 0.f;
    x[juce::jlimit (0, kGenres - 1, genre)] = 1.f;
    x[kGenres + juce::jlimit (0, 2, style)] = 1.f;
    for (int i = 0; i < 4; ++i) x[kGenres + 3 + i] = noise[i];
}

void DrumBrain::forward (const Net& n, const float* x, float* h, float* z)
{
    for (int i = 0; i < kHid; ++i)
    {
        float s = n.b1[i];
        for (int k = 0; k < kIn; ++k) s += n.w1[i][k] * x[k];
        h[i] = std::tanh (s);
    }
    for (int j = 0; j < kOut; ++j)
    {
        float s = n.b2[j];
        for (int i = 0; i < kHid; ++i) s += n.w2[j][i] * h[i];
        z[j] = s;
    }
}

void DrumBrain::initNet (Net& n)
{
    juce::Random r (99);
    for (int i = 0; i < kHid; ++i)
    {
        for (int k = 0; k < kIn; ++k) n.w1[i][k] = (r.nextFloat() * 2.f - 1.f) * 0.5f;
        n.b1[i] = 0.f;
    }
    for (int j = 0; j < kOut; ++j)
    {
        for (int i = 0; i < kHid; ++i) n.w2[j][i] = (r.nextFloat() * 2.f - 1.f) * 0.05f;
        n.b2[j] = j < kHalf ? -1.5f : 0.f;
    }
}

// Corpus de entrenamiento: semilla del genero + variaciones segun el estilo
void DrumBrain::buildTarget (int genre, int style, juce::Random& r, Target& t)
{
    static const int ghostSteps[5] { 3, 7, 9, 11, 15 }, syncSteps[5] { 3, 6, 10, 11, 14 };
    const LearnedGroove* lg = learnedFor (genre);
    const bool useLearned = lg != nullptr && r.nextFloat() < 0.6f;   // mezcla grooves aprendidos de las canciones
    auto in = [] (int s, const int* a) { for (int i = 0; i < 5; ++i) if (a[i] == s) return true; return false; };

    for (int p = 0; p < kParts; ++p)
        for (int s = 0; s < kSteps; ++s)
        {
            const char c = kSeeds[genre][p][s % 16];
            int v = c == 'X' ? 120 : (c == 'x' ? 100 : (c == 'g' ? 55 : 0));
            if (p == Cymbal && s >= 16) v = 0;                    // crash solo al inicio del patron
            const int s16 = s % 16;

            if (style == 0)
            {
                if (v && r.nextFloat() < 0.03f) v = 0;
                else if (! v && (p == Kick || p == HiHat) && r.nextFloat() < 0.015f) v = 70;
            }
            else if (style == 1)
            {
                if (! v && p == Snare && in (s16, ghostSteps) && r.nextFloat() < 0.3f) v = 48 + r.nextInt (14);
                if (! v && p == Kick && in (s16, syncSteps) && r.nextFloat() < 0.18f) v = 85 + r.nextInt (15);
                if (v && p == HiHat && r.nextFloat() < 0.1f) v = 0;
                if (v && p == HiHat && (s & 1)) v = juce::jmax (30, v - 20);
            }
            else
            {
                if (! v && p == HiHat && r.nextFloat() < 0.45f) v = 60 + r.nextInt (30);
                if (! v && p == Kick && r.nextFloat() < 0.2f) v = 90;
                if (! v && p == Perc && r.nextFloat() < 0.12f) v = 50;
                if (p == Cymbal && s == 0 && r.nextFloat() < 0.7f) v = 110;
            }
            if (useLearned && (p == HiHat || p == Kick))
            {
                const float prob = (float) (p == HiHat ? lg->hat[s16] : lg->kick[s16]) * 0.01f
                                   * (style == 2 ? 1.15f : (style == 0 ? 0.9f : 1.f));
                const bool hit = r.nextFloat() < prob;
                if (p == HiHat) v = hit ? (int) lg->vel[s16] : 0;
                else if (hit && v == 0) v = (int) ((float) lg->vel[s16] * 0.9f);   // el bombo suave se suma a la semilla
            }
            if (s >= 28 && style >= 1 && (p == Snare || p == Tom) && r.nextFloat() < (style == 2 ? 0.55f : 0.3f))
                v = 70 + (s - 28) * 10;

            if (v)
            {
                v += r.nextInt (17) - 8;
                if ((p == HiHat || p == Perc) && s16 % 4 == 0) v += 8;
                v = juce::jlimit (30, 127, v);
            }
            t.on[p * kSteps + s] = v > 0 ? 1.f : 0.f;
            t.vel[p * kSteps + s] = (float) v / 127.f;
        }
}

//==============================================================================
void DrumBrain::train (Net& n, std::vector<TS>& data, int epochs, bool report)
{
    if (data.empty()) return;
    float lrOut = 0.05f, lrHid = 0.01f;
    std::vector<int> idx (data.size());
    for (size_t i = 0; i < idx.size(); ++i) idx[i] = (int) i;
    juce::Random sh (7);

    float h[kHid], z[kOut], dz[kOut], dh[kHid];
    for (int e = 0; e < epochs; ++e)
    {
        for (int i = (int) idx.size() - 1; i > 0; --i) std::swap (idx[(size_t) i], idx[(size_t) sh.nextInt (i + 1)]);
        for (int id : idx)
        {
            const TS& s = data[(size_t) id];
            forward (n, s.x, h, z);
            for (int j = 0; j < kHalf; ++j)
            {
                dz[j] = (sigmoid (z[j]) - s.t.on[j]) * s.w;
                const float v = sigmoid (z[kHalf + j]);
                const bool mask = (! s.dislike) && s.t.on[j] > 0.5f;
                dz[kHalf + j] = mask ? (v - s.t.vel[j]) * v * (1.f - v) * s.w : 0.f;
            }
            for (int i = 0; i < kHid; ++i) dh[i] = 0.f;
            for (int j = 0; j < kOut; ++j)
            {
                if (dz[j] == 0.f) continue;
                for (int i = 0; i < kHid; ++i)
                {
                    dh[i] += n.w2[j][i] * dz[j];
                    n.w2[j][i] -= lrOut * dz[j] * h[i];
                }
                n.b2[j] -= lrOut * dz[j];
            }
            for (int i = 0; i < kHid; ++i)
            {
                const float dp = dh[i] * (1.f - h[i] * h[i]);
                for (int k = 0; k < kIn; ++k) n.w1[i][k] -= lrHid * dp * s.x[k];
                n.b1[i] -= lrHid * dp;
            }
        }
        lrOut *= 0.97f; lrHid *= 0.97f;
        if (report) prog.store ((float) (e + 1) / (float) epochs);
    }
}

void DrumBrain::bootstrap()
{
    auto work = std::make_unique<Net>();
    initNet (*work);
    juce::Random r (1234);
    std::vector<TS> data;
    data.reserve ((size_t) kGenres * 3 * 30);
    for (int g = 0; g < kGenres; ++g)
        for (int st = 0; st < 3; ++st)
            for (int k = 0; k < 30; ++k)
            {
                TS s {};
                const float noise[4] { r.nextFloat() - 0.5f, r.nextFloat() - 0.5f, r.nextFloat() - 0.5f, r.nextFloat() - 0.5f };
                makeInput (g, st, noise, s.x);
                buildTarget (g, st, r, s.t);
                s.w = 1.f; s.dislike = false;
                data.push_back (s);
            }
    train (*work, data, 40, true);
    const juce::ScopedLock sl (lock);
    net = *work;
}

DrumBrain::TS DrumBrain::makeFbSample (const Net& n, const Fb& f) const
{
    TS s {};
    const float noise[4] { 0.f, 0.f, 0.f, 0.f };
    makeInput (f.genre, f.style, noise, s.x);
    s.t = f.t;
    s.w = f.like ? 1.f : 0.5f;
    s.dislike = ! f.like;
    if (! f.like)    // NOPE: baja la probabilidad de los golpes de ese patron, el resto no se toca
    {
        float h[kHid], z[kOut];
        forward (n, s.x, h, z);
        for (int j = 0; j < kHalf; ++j)
            s.t.on[j] = f.t.on[j] > 0.5f ? 0.3f : sigmoid (z[j]);
    }
    return s;
}

void DrumBrain::trainFeedbackJob()
{
    auto work = std::make_unique<Net>();
    std::vector<Fb> snap;
    { const juce::ScopedLock sl (lock); *work = net; snap = replay; }

    std::vector<TS> data;
    const size_t from = snap.size() > 24 ? snap.size() - 24 : 0;
    for (size_t i = from; i < snap.size(); ++i)
        for (int k = 0; k < 3; ++k) data.push_back (makeFbSample (*work, snap[i]));

    juce::Random r ((int) juce::Time::getMillisecondCounter());
    for (int i = 0; i < 120; ++i)        // muestras del corpus para no olvidar lo basico
    {
        TS s {};
        const int g = r.nextInt (kGenres), st = r.nextInt (3);
        const float noise[4] { r.nextFloat() - 0.5f, r.nextFloat() - 0.5f, r.nextFloat() - 0.5f, r.nextFloat() - 0.5f };
        makeInput (g, st, noise, s.x);
        buildTarget (g, st, r, s.t);
        s.w = 1.f; s.dislike = false;
        data.push_back (s);
    }
    train (*work, data, 12, false);
    { const juce::ScopedLock sl (lock); net = *work; }
    save();
}

//==============================================================================
juce::File DrumBrain::modelFile() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("TapeLab").getChildFile ("DRUMLAB").getChildFile ("model_v2.bin");
}

void DrumBrain::save()
{
    const juce::ScopedLock sl (lock);
    auto f = modelFile();
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    juce::FileOutputStream out (f);
    if (! out.openedOk()) return;
    out.writeInt (0x444c4231); out.writeInt (2);
    out.writeInt (kIn); out.writeInt (kHid); out.writeInt (kOut);
    for (int i = 0; i < kHid; ++i) { for (int k = 0; k < kIn; ++k) out.writeFloat (net.w1[i][k]); out.writeFloat (net.b1[i]); }
    for (int j = 0; j < kOut; ++j) { for (int i = 0; i < kHid; ++i) out.writeFloat (net.w2[j][i]); out.writeFloat (net.b2[j]); }
    out.writeInt ((int) replay.size());
    for (auto& r : replay)
    {
        out.writeInt (r.genre); out.writeInt (r.style); out.writeInt (r.like ? 1 : 0);
        for (int j = 0; j < kHalf; ++j) { out.writeFloat (r.t.on[j]); out.writeFloat (r.t.vel[j]); }
    }
    out.flush();
}

bool DrumBrain::load()
{
    auto f = modelFile();
    if (! f.existsAsFile()) return false;
    juce::FileInputStream in (f);
    if (! in.openedOk()) return false;
    if (in.readInt() != 0x444c4231 || in.readInt() != 2) return false;
    if (in.readInt() != kIn || in.readInt() != kHid || in.readInt() != kOut) return false;
    const juce::ScopedLock sl (lock);
    for (int i = 0; i < kHid; ++i) { for (int k = 0; k < kIn; ++k) net.w1[i][k] = in.readFloat(); net.b1[i] = in.readFloat(); }
    for (int j = 0; j < kOut; ++j) { for (int i = 0; i < kHid; ++i) net.w2[j][i] = in.readFloat(); net.b2[j] = in.readFloat(); }
    const int cnt = in.readInt();
    if (cnt < 0 || cnt > 1000) return false;
    replay.clear();
    for (int c = 0; c < cnt; ++c)
    {
        Fb r {};
        r.genre = in.readInt(); r.style = in.readInt(); r.like = in.readInt() != 0;
        for (int j = 0; j < kHalf; ++j) { r.t.on[j] = in.readFloat(); r.t.vel[j] = in.readFloat(); }
        replay.push_back (r);
    }
    return true;
}

void DrumBrain::start()
{
    if (started.exchange (true)) return;
    pool.addJob ([this]
    {
        if (! load()) { bootstrap(); save(); }
        prog.store (1.f);
        ready.store (true);
    });
}

void DrumBrain::resetModel()
{
    ready.store (false);
    prog.store (0.f);
    pool.addJob ([this]
    {
        { const juce::ScopedLock sl (lock); replay.clear(); }
        bootstrap();
        save();
        prog.store (1.f);
        ready.store (true);
    });
}

int DrumBrain::numFeedback() const
{
    const juce::ScopedLock sl (lock);
    return (int) replay.size();
}

//==============================================================================
bool DrumBrain::generate (int genre, int style, float creativity, const bool* present, Pattern& out)
{
    if (! ready.load()) return false;
    genre = juce::jlimit (0, kGenres - 1, genre);
    style = juce::jlimit (0, 2, style);

    float x[kIn], h[kHid], z[kOut];
    const float noise[4] { rng.nextFloat() - 0.5f, rng.nextFloat() - 0.5f, rng.nextFloat() - 0.5f, rng.nextFloat() - 0.5f };
    makeInput (genre, style, noise, x);
    { const juce::ScopedLock sl (lock); forward (net, x, h, z); }

    const float T = 0.75f + juce::jlimit (0.f, 1.f, creativity) * 0.9f;
    out = Pattern();
    const auto* lg = learnedFor (genre);
    const int jitter = lg != nullptr ? lg->humanize : (style == 1 ? 3 : (style == 2 ? 2 : 1));   // humanizacion medida

    for (int p = 0; p < kParts; ++p)
    {
        if (! present[p]) continue;
        int bestStep = 0; float bestZ = -1e9f; bool any = false;
        for (int s = 0; s < kSteps; ++s)
        {
            const int j = p * kSteps + s;
            if (z[j] > bestZ) { bestZ = z[j]; bestStep = s; }
            if (rng.nextFloat() < sigmoid (z[j] / T))
            {
                const int v = (int) (sigmoid (z[kHalf + j]) * 127.f) + rng.nextInt (13) - 6;
                out.vel[p][s] = (uint8_t) juce::jlimit (35, 127, v);
                out.micro[p][s] = (int8_t) (rng.nextInt (2 * jitter + 1) - jitter);
                any = true;
            }
        }
        if (! any && (p == Kick || p == Snare)) out.vel[p][bestStep] = 100;   // kick y snare nunca quedan vacios
    }
    out.swing = juce::jlimit (0.f, 1.f, kGenreSwing[genre] + (style == 1 && lg == nullptr ? 0.1f : 0.f));
    return true;
}

void DrumBrain::feedback (int genre, int style, const Pattern& pat, bool like)
{
    if (! ready.load()) return;
    Fb f {};
    f.genre = juce::jlimit (0, kGenres - 1, genre);
    f.style = juce::jlimit (0, 2, style);
    f.like = like;
    for (int p = 0; p < kParts; ++p)
        for (int s = 0; s < kSteps; ++s)
        {
            f.t.on[p * kSteps + s] = pat.vel[p][s] > 0 ? 1.f : 0.f;
            f.t.vel[p * kSteps + s] = (float) pat.vel[p][s] / 127.f;
        }
    {
        const juce::ScopedLock sl (lock);
        replay.push_back (f);
        if (replay.size() > 200) replay.erase (replay.begin());
    }
    pool.addJob ([this] { trainFeedbackJob(); });
}
} // namespace dl
