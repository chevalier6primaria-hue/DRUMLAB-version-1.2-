#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "KitSynth.h"
#include "Profile.h"
#include "ChatEngine.h"

using namespace dl;

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout DrumlabAudioProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    auto addF = [&] (const String& id, const String& name, float lo, float hi, float step, float def)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, step), def));
    };

    l.add (std::make_unique<AudioParameterBool> (ParameterID { "seq", 1 }, "Pattern Play", true));
    StringArray genres;
    for (int g = 0; g < kGenres; ++g) genres.add (genreName (g));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "genre", 1 }, "Genre", genres, 0));
    addF ("creativity", "Creativity", 0.f, 100.f, 0.1f, 40.f);
    addF ("swing", "Swing", 0.f, 100.f, 0.1f, 0.f);

    for (int p = 0; p < kParts; ++p)
    {
        const String n (partName (p));
        addF ("vol" + String (p),  n + " Volume", -24.f, 6.f, 0.1f, 0.f);
        addF ("pan" + String (p),  n + " Pan",    -1.f,  1.f, 0.01f, 0.f);
        addF ("tune" + String (p), n + " Tune",  -12.f, 12.f, 0.1f, 0.f);
    }

    const MasterSettings d {};
    for (int i = 0; i < kMasterN; ++i)
    {
        float lo, hi;
        masterRange (i, lo, hi);
        addF (masterId (i), String ("Master ") + masterLabel (i), lo * masterScale (i), hi * masterScale (i), 0.1f, d.v[i] * masterScale (i));
    }
    for (int p = 0; p < kParts; ++p)               // efectos por parte
        for (int i = 0; i < kPartFxN; ++i)
        {
            float lo, hi;
            partFxRange (i, lo, hi);
            addF (partFxId (p, i), String (partName (p)) + " " + partFxLabel (i), lo * partFxScale (i), hi * partFxScale (i), 0.1f, 0.f);
        }
    for (int i = 0; i < FxRack::kSlots; ++i)       // rack AVANZADO
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "fxbyp" + String (i), 1 }, "Rack Bypass " + String (i + 1), false));
    return l;
}

DrumlabAudioProcessor::DrumlabAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (int p = 0; p < kParts; ++p)
    {
        pVol[p]  = apvts.getRawParameterValue ("vol" + juce::String (p));
        pPan[p]  = apvts.getRawParameterValue ("pan" + juce::String (p));
        pTune[p] = apvts.getRawParameterValue ("tune" + juce::String (p));
    }
    for (int i = 0; i < kMasterN; ++i) pM[i] = apvts.getRawParameterValue (masterId (i));
    pSeq = apvts.getRawParameterValue ("seq");
    pSwing = apvts.getRawParameterValue ("swing");
    pGenre = apvts.getRawParameterValue ("genre");
    for (int p = 0; p < kParts; ++p)
    {
        for (int i = 0; i < kPartFxN; ++i) pFx[p][i] = apvts.getRawParameterValue (partFxId (p, i));
        pLp[p] = pbL[p];
        pRp[p] = pbR[p];
    }
    for (int i = 0; i < FxRack::kSlots; ++i) pByp[i] = apvts.getRawParameterValue ("fxbyp" + juce::String (i));
    engine.setBank (&bank);
    {   // gusto aprendido de los remates
        const auto f = tasteFile();
        if (f.existsAsFile()) { juce::MemoryBlock mb; if (f.loadFileAsData (mb)) fillTaste.fromBytes ((const uint8_t*) mb.getData(), mb.getSize()); }
    }
    { Profile pf; rack.setExtraFolders (pf.extraFolders); }   // carpetas VST3 extra elegidas en AVANZADO
    rack.rescan();
    startTimer (1000);
}

DrumlabAudioProcessor::~DrumlabAudioProcessor()
{
    stopTimer();
    cancelPendingUpdate();
    pool.removeAllJobs (true, 10000);
}

bool DrumlabAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void DrumlabAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    fs = sampleRate;
    engine.prepare (sampleRate);
    master.prepare (sampleRate);
    partFx.prepare (sampleRate);
    rack.prepare (sampleRate, samplesPerBlock);
    seenPatVersion = -1;
    lastAud = -1;
    audPpq = 0.0;
}

double DrumlabAudioProcessor::getBpm() const
{
    const double h = (double) hostBpm.load();
    return h > 0.0 ? h : 120.0;
}

//==============================================================================
// Hilo de audio: sin asignaciones, sin bloqueos (solo try-lock del patron) ni E/S.
void DrumlabAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (buffer.getNumChannels() < 2 || n == 0) return;
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    const int pv = patVersion.load();
    if (pv != seenPatVersion)
    {
        const juce::SpinLock::ScopedTryLockType tl (patLock);
        if (tl.isLocked()) { for (int i = 0; i < kPatSlots; ++i) localPat[i] = patterns[i]; seenPatVersion = pv; }
    }

    for (int p = 0; p < kParts; ++p) engine.setPartMix (p, pVol[p]->load(), pPan[p]->load(), pTune[p]->load());

    // tempo / posicion del host
    double ppq = 0.0, bpm = -1.0;
    bool playing = false, ppqValid = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            playing = pos->getIsPlaying();
            if (auto pp = pos->getPpqPosition()) { ppq = *pp; ppqValid = true; }
        }
    if (bpm > 0.0) hostBpm.store ((float) bpm);
    const double useBpm = bpm > 0.0 ? bpm : getBpm();
    const double bps = useBpm / 60.0 / fs;

    int nEv = 0;

    // golpes desde la interfaz (clic en la bateria)
    {
        int s1, z1, s2, z2;
        uiFifo.prepareToRead (uiFifo.getNumReady(), s1, z1, s2, z2);
        for (int i = 0; i < z1 + z2; ++i)
        {
            const int code = uiBuf[i < z1 ? s1 + i : s2 + (i - z1)];
            if (nEv < kMaxEv) ev[nEv++] = { 0, code / 1000, (float) (code % 1000) / 127.f };
        }
        uiFifo.finishedRead (z1 + z2);
    }

    // notas MIDI
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isNoteOn()) continue;
        const int part = noteToPart (m.getNoteNumber());
        if (part >= 0 && nEv < kMaxEv) ev[nEv++] = { juce::jlimit (0, n - 1, meta.samplePosition), part, m.getFloatVelocity() };
    }

    // secuenciador: opcion en audicion (reloj interno) o patron actual (sigue al transporte del host)
    const int aud = auditionOpt.load();
    if (aud != lastAud) { lastAud = aud; audPpq = 0.0; }
    float step = -1.f;
    if ((aud >= 0 && aud < 2 * kOptions) || aud == kAuditionMain)
    {
        Pattern tmp = aud == kAuditionMain ? localPat[0] : localPat[1 + aud];
        if (aud == kAuditionMain) tmp.swing = pSwing->load() * 0.01f;
        nEv += sequencerEvents (tmp, audPpq, bps, n, 0.0, ev + nEv, kMaxEv - nEv);
        step = (float) std::fmod (audPpq * 4.0, (double) kSteps);
        audPpq += bps * (double) n;
    }
    else if (pSeq->load() > 0.5f && playing && ppqValid)
    {
        Pattern tmp = localPat[0];
        tmp.swing = pSwing->load() * 0.01f;
        nEv += sequencerEvents (tmp, ppq, bps, n, 0.0, ev + nEv, kMaxEv - nEv);
        step = (float) std::fmod (ppq * 4.0, (double) kSteps);
    }
    playStep.store (step);

    for (int i = 1; i < nEv; ++i)       // ordenar todos los eventos del bloque
    {
        const auto e = ev[i];
        int j = i - 1;
        while (j >= 0 && ev[j].offset > e.offset) { ev[j + 1] = ev[j]; --j; }
        ev[j + 1] = e;
    }

    // cada parte se renderiza por separado, pasa por su cadena de efectos y se suma al master (trozos de 512 muestras)
    PartFxSettings pfx[kParts];
    bool has[kParts];
    for (int p = 0; p < kParts; ++p)
    {
        has[p] = bank.has (p);
        for (int i = 0; i < kPartFxN; ++i) pfx[p].v[i] = pFx[p][i]->load() / partFxScale (i);
    }
    engine.writeMain = false;
    for (int p = 0; p < kParts; ++p) engine.setPartShape (p, pfx[p].v[pfAttack], pfx[p].v[pfLength]);
    int evIdx = 0;
    for (int pos = 0; pos < n; pos += PartFxBank::kChunk)
    {
        const int len = juce::jmin (PartFxBank::kChunk, n - pos);
        for (int p = 0; p < kParts; ++p) { std::fill (pbL[p], pbL[p] + len, 0.f); std::fill (pbR[p], pbR[p] + len, 0.f); }
        int nc = 0;
        while (evIdx < nEv && ev[evIdx].offset < pos + len) { evChunk[nc] = ev[evIdx]; evChunk[nc].offset -= pos; ++nc; ++evIdx; }
        engine.process (evChunk, nc, L + pos, R + pos, len, pLp, pRp);
        partFx.process (pLp, pRp, len, pfx, has, L + pos, R + pos, useBpm);
    }

    MasterSettings ms;
    for (int i = 0; i < kMasterN; ++i) ms.v[i] = pM[i]->load() / masterScale (i);
    master.process (L, R, n, ms, useBpm);

    bool byp[FxRack::kSlots];                       // plugins propios alojados (AVANZADO), despues del master
    for (int i = 0; i < FxRack::kSlots; ++i) byp[i] = pByp[i]->load() > 0.5f;
    rack.process (buffer, byp);

    const float pk = juce::jmax (buffer.getMagnitude (0, 0, n), buffer.getMagnitude (1, 0, n));
    outLevel.store (outLevel.load() * 0.85f + pk * 0.15f);
}

void DrumlabAudioProcessor::triggerFromUI (int part, float vel)
{
    int s1, z1, s2, z2;
    uiFifo.prepareToWrite (1, s1, z1, s2, z2);
    if (z1 > 0) { uiBuf[s1] = part * 1000 + (int) (juce::jlimit (0.f, 1.f, vel) * 127.f); uiFifo.finishedWrite (1); }
}

//==============================================================================
// Kit
void DrumlabAudioProcessor::loadAsync (int part, const juce::File& f)
{
    pool.addJob ([this, part, f]
    {
        if (auto s = loadSampleFile (f)) bank.set (part, s);
    });
}

void DrumlabAudioProcessor::synthAsync (int style, juce::uint32 seed)
{
    const double sr = fs;
    pool.addJob ([this, style, seed, sr]
    {
        for (int p = 0; p < kParts; ++p)
            if (auto s = synthPart (p, style, seed, sr)) bank.set (p, s);
    });
}

void DrumlabAudioProcessor::assignFile (int part, const juce::File& f)
{
    apvts.state.setProperty ("src" + juce::String (part), 2, nullptr);
    apvts.state.setProperty ("path" + juce::String (part), f.getFullPathName(), nullptr);
    loadAsync (part, f);
}

void DrumlabAudioProcessor::clearPart (int part)
{
    apvts.state.setProperty ("src" + juce::String (part), 0, nullptr);
    bank.clear (part);
}

void DrumlabAudioProcessor::clearKit()
{
    for (int p = 0; p < kParts; ++p) clearPart (p);
}

void DrumlabAudioProcessor::defaultKit (int genre)
{
    const int style = genreKitStyle (genre);
    const juce::uint32 seed = (juce::uint32) juce::Random::getSystemRandom().nextInt (1000000) + 1u;
    apvts.state.setProperty ("kitStyle", style, nullptr);
    apvts.state.setProperty ("kitSeed", (int) seed, nullptr);
    for (int p = 0; p < kParts; ++p) apvts.state.setProperty ("src" + juce::String (p), 1, nullptr);
    synthAsync (style, seed);
}

juce::String DrumlabAudioProcessor::partLabel (int part) const { return bank.getName (part); }

//==============================================================================
// Patrones
Pattern DrumlabAudioProcessor::getPattern (int slot) const
{
    const juce::SpinLock::ScopedLockType sl (patLock);
    return patterns[juce::jlimit (0, kPatSlots - 1, slot)];
}

void DrumlabAudioProcessor::setPattern (int slot, const Pattern& p)
{
    slot = juce::jlimit (0, kPatSlots - 1, slot);
    {
        const juce::SpinLock::ScopedLockType sl (patLock);
        patterns[slot] = p;
        ++patVersion;
    }
    if (slot == 0)
    {
        juce::MemoryBlock mb (&p, sizeof (Pattern));
        apvts.state.setProperty ("pattern", mb.toBase64Encoding(), nullptr);
    }
}

//==============================================================================
// Masterizacion automatica
MasterSettings DrumlabAudioProcessor::readMaster() const
{
    MasterSettings s;
    for (int i = 0; i < kMasterN; ++i) s.v[i] = pM[i]->load() / masterScale (i);
    return s;
}

DrumlabAudioProcessor::RenderJob DrumlabAudioProcessor::snapshot (int bars) const
{
    RenderJob j;
    j.pat = getPattern (0);
    j.pat.swing = pSwing->load() * 0.01f;
    for (int p = 0; p < kParts; ++p)
    {
        j.vol[p] = pVol[p]->load(); j.pan[p] = pPan[p]->load(); j.tune[p] = pTune[p]->load();
        j.present[p] = bank.has (p);
        for (int i = 0; i < kPartFxN; ++i) j.pfx[p].v[i] = pFx[p][i]->load() / partFxScale (i);
    }
    j.bpm = juce::jlimit (30.0, 300.0, getBpm());
    j.sr = fs;
    {
        const juce::SpinLock::ScopedLockType sl (patLock);
        if (hasFill) { j.fillPat = currentFill; j.fillStart = currentFillStart; j.fillValid = true; }
    }
    j.bars = bars;
    j.genre = (int) std::round (pGenre->load());
    j.ms = readMaster();
    return j;
}

void DrumlabAudioProcessor::autoMaster()
{
    const auto j = snapshot (2);
    pool.addJob ([this, j] { runAutoMaster (j); });
}

void DrumlabAudioProcessor::runAutoMaster (const RenderJob& j)
{
    //                              low   mid    high  comp   punch  sat    width  verb   delay  loud  out
    static const float kProf[kGenres][kMasterN] = {
        /* TRAP       */ { 3.f,  -1.f,   1.5f, .35f, .40f, .25f, 1.10f, .12f, .12f, .50f, 0.f },
        /* INDIE ROCK */ { 1.f,   1.f,   1.f,  .30f, .45f, .15f, 1.10f, .22f, .08f, .40f, 0.f },
        /* POP        */ { 1.f,   0.f,   2.f,  .45f, .35f, .10f, 1.20f, .18f, .10f, .60f, 0.f },
        /* ELECTRONIC */ { 2.f,  -.5f,   2.f,  .50f, .40f, .20f, 1.25f, .15f, .15f, .65f, 0.f },
        /* R&B        */ { 2.f,   0.f,   1.f,  .30f, .25f, .10f, 1.15f, .25f, .15f, .45f, 0.f },
        /* FOLK       */ { 0.f,   1.f,   .5f,  .20f, .30f, .05f, 1.00f, .25f, .05f, .30f, 0.f },
        /* HIP-HOP    */ { 2.5f,  .5f,  -.5f,  .40f, .45f, .30f, 1.00f, .10f, .08f, .50f, 0.f },
        /* REGGAETON  */ { 3.f,   0.f,   1.5f, .40f, .40f, .20f, 1.10f, .12f, .12f, .60f, 0.f },
        /* DNB        */ { 2.f,  -1.f,   2.5f, .50f, .35f, .25f, 1.20f, .10f, .10f, .70f, 0.f },
        /* LO-FI      */ { 1.f,  -1.f,  -4.f,  .30f, .20f, .40f, 0.90f, .20f, .12f, .35f, 0.f }
    };

    MasterSettings out;
    for (int i = 0; i < kMasterN; ++i) out.v[i] = kProf[juce::jlimit (0, kGenres - 1, j.genre)][i];

    bool any = false;
    for (int p = 0; p < kParts; ++p) any = any || j.present[p];
    if (any)
    {
        // se renderiza el patron y se mide: nivel, balance graves / agudos
        juce::AudioBuffer<float> b;
        renderOffline (j, -1, b);
        const int N = juce::jmin (b.getNumSamples(), (int) (j.bars * 4.0 * 60.0 / j.bpm * j.sr));
        const float* l = b.getReadPointer (0);
        const float* r = b.getReadPointer (1);
        const float a1 = 1.f - std::exp (-6.2831853f * 150.f / (float) j.sr);
        const float a2 = 1.f - std::exp (-6.2831853f * 6000.f / (float) j.sr);
        float lp1 = 0.f, lp2 = 0.f;
        double eT = 0.0, eL = 0.0, eH = 0.0;
        for (int i = 0; i < N; ++i)
        {
            const float x = 0.5f * (l[i] + r[i]);
            lp1 += a1 * (x - lp1);
            lp2 += a2 * (x - lp2);
            eT += (double) x * x; eL += (double) lp1 * lp1; eH += (double) (x - lp2) * (x - lp2);
        }
        const double rmsDb = 10.0 * std::log10 (eT / juce::jmax (1, N) + 1e-12);
        const double lowR = eL / (eT + 1e-12), highR = eH / (eT + 1e-12);

        if (rmsDb < -24.0)      out.v[mLoud] += 0.2f;
        else if (rmsDb > -16.0) out.v[mLoud] -= 0.15f;
        if (lowR > 0.8)         out.v[mLow] -= 1.5f;
        else if (lowR < 0.3)    out.v[mLow] += 1.5f;
        if (highR > 0.25)       out.v[mHigh] -= 1.5f;
        else if (highR < 0.03)  out.v[mHigh] += 1.5f;
    }
    for (int i = 0; i < kMasterN; ++i)
    {
        float lo, hi;
        masterRange (i, lo, hi);
        out.v[i] = juce::jlimit (lo, hi, out.v[i]);
    }
    { const juce::ScopedLock sl (pendingLock); pendingMaster = out; }
    masterPending = true;
    triggerAsyncUpdate();
}

void DrumlabAudioProcessor::handleAsyncUpdate()      // hilo de interfaz
{
    if (masterPending.exchange (false))
    {
        MasterSettings m;
        { const juce::ScopedLock sl (pendingLock); m = pendingMaster; }
        for (int i = 0; i < kMasterN; ++i)
            if (auto* p = apvts.getParameter (masterId (i)))
                p->setValueNotifyingHost (p->convertTo0to1 (m.v[i] * masterScale (i)));
        ++masterRev;
    }
    const int mask = pendingMask.exchange (0);
    if (mask != 0)
    {
        PartFxSettings pf[kParts];
        { const juce::ScopedLock sl (pendingLock); for (int p = 0; p < kParts; ++p) pf[p] = pendingPart[p]; }
        for (int p = 0; p < kParts; ++p)
            if (mask & (1 << p))
                for (int i = 0; i < kPartFxN; ++i)
                    if (auto* prm = apvts.getParameter (partFxId (p, i)))
                        prm->setValueNotifyingHost (prm->convertTo0to1 (pf[p].v[i] * partFxScale (i)));
        ++chainRev;
    }
}

PartFxSettings DrumlabAudioProcessor::readPartFx (int part) const
{
    PartFxSettings s;
    const int p = juce::jlimit (0, kParts - 1, part);
    for (int i = 0; i < kPartFxN; ++i) s.v[i] = pFx[p][i]->load() / partFxScale (i);
    return s;
}

// IA de cadenas: genero + analisis de cada sample -> ajustes de las partes que indique la mascara
void DrumlabAudioProcessor::generatePartChain (int genre, int partMask, int variation)
{
    std::array<std::shared_ptr<Sample>, kParts> smp;
    for (int p = 0; p < kParts; ++p) if (partMask & (1 << p)) smp[(size_t) p] = bank.getOwned (p);
    pool.addJob ([this, genre, partMask, variation, smp]
    {
        PartFxSettings out[kParts];
        for (int p = 0; p < kParts; ++p)
            if (partMask & (1 << p)) out[p] = generateChain (genre, p, analyzeTraits (smp[(size_t) p].get()), variation);
        { const juce::ScopedLock sl (pendingLock); for (int p = 0; p < kParts; ++p) if (partMask & (1 << p)) pendingPart[p] = out[p]; }
        pendingMask.fetch_or (partMask);
        triggerAsyncUpdate();
    });
}

//==============================================================================
// Exportacion offline (mas rapida que tiempo real)
void DrumlabAudioProcessor::renderOffline (const RenderJob& j, int onlyPart, juce::AudioBuffer<float>& out)
{
    auto eng = std::make_unique<DrumEngine>();
    eng->prepare (j.sr);
    eng->setBank (&bank);
    eng->writeMain = false;
    for (int p = 0; p < kParts; ++p) eng->setPartMix (p, j.vol[p], j.pan[p], j.tune[p]);
    auto fxb = std::make_unique<PartFxBank>();
    fxb->prepare (j.sr);
    for (int p = 0; p < kParts; ++p) eng->setPartShape (p, j.pfx[p].v[pfAttack], j.pfx[p].v[pfLength]);

    const double bps = j.bpm / 60.0 / j.sr;
    const int body = (int) ((double) j.bars * 4.0 / bps);
    const int total = body + (int) (1.5 * j.sr);
    out.setSize (2, total);
    out.clear();

    constexpr int C = PartFxBank::kChunk;
    std::vector<DrumEngine::Event> evv (512);
    std::vector<float> storage ((size_t) kParts * 2 * C);
    float* pl[kParts];
    float* pr[kParts];
    for (int p = 0; p < kParts; ++p) { pl[p] = storage.data() + (size_t) p * 2 * C; pr[p] = pl[p] + C; }

    for (int pos = 0; pos < total; pos += C)
    {
        const int nn = juce::jmin (C, total - pos);
        for (int p = 0; p < kParts; ++p) { std::fill (pl[p], pl[p] + nn, 0.f); std::fill (pr[p], pr[p] + nn, 0.f); }
        const double ppq0 = (double) pos * bps;
        int ne = 0;
        if (j.useFill)
        {
            // groove en todos los ciclos de 2 compases menos el ultimo, que lleva el remate
            const double loopBeats = kSteps * 0.25, lastLoopStart = std::floor (((double) j.bars * 4.0 - 0.001) / loopBeats) * loopBeats;
            ne = sequencerEvents (j.pat, ppq0, bps, nn, lastLoopStart, evv.data(), 512);
            std::vector<DrumEngine::Event> e2 (512);
            const int n2 = sequencerEvents (j.fillPat, ppq0, bps, nn, (double) j.bars * 4.0, e2.data(), 512);
            for (int i = 0; i < n2 && ne < 512; ++i)
                if (ppq0 + (double) e2[(size_t) i].offset * bps >= lastLoopStart) evv[(size_t) ne++] = e2[(size_t) i];
            for (int i = 1; i < ne; ++i)
            {
                const auto e = evv[(size_t) i];
                int k = i - 1;
                while (k >= 0 && evv[(size_t) k].offset > e.offset) { evv[(size_t) k + 1] = evv[(size_t) k]; --k; }
                evv[(size_t) k + 1] = e;
            }
        }
        else ne = sequencerEvents (j.pat, ppq0, bps, nn, (double) j.bars * 4.0, evv.data(), 512);
        if (onlyPart >= 0)
        {
            int w = 0;
            for (int i = 0; i < ne; ++i) if (evv[(size_t) i].part == onlyPart) evv[(size_t) w++] = evv[(size_t) i];
            ne = w;
        }
        float* oL = out.getWritePointer (0) + pos;
        float* oR = out.getWritePointer (1) + pos;
        eng->process (evv.data(), ne, oL, oR, nn, pl, pr);
        fxb->process (pl, pr, nn, j.pfx, j.present, oL, oR, j.bpm);
    }
}

bool DrumlabAudioProcessor::writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
    if (w == nullptr) return false;
    const bool ok = w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    w.reset();
    return ok;
}

void DrumlabAudioProcessor::finishExport (int status, const juce::Array<juce::File>& files, const juce::String& msg)
{
    {
        const juce::ScopedLock sl (exportLock);
        exportFiles = files;
        exportMsg = msg;
    }
    exportStatus = status;
    ++exportSerial;
}

juce::String DrumlabAudioProcessor::getExportMessage() const { const juce::ScopedLock sl (exportLock); return exportMsg; }
juce::Array<juce::File> DrumlabAudioProcessor::getExportFiles() const { const juce::ScopedLock sl (exportLock); return exportFiles; }

void DrumlabAudioProcessor::startExport (const ExportRequest& rq)
{
    if (exportStatus.load() == 1) return;
    auto j = snapshot (juce::jlimit (1, 16, rq.bars));
    j.stems = rq.stems;
    j.fillPat.swing = j.pat.swing;
    j.useFill = rq.withFill && j.fillValid;
    j.target = rq.target;
    j.baseName = rq.baseName;
    exportStatus = 1;
    pool.addJob ([this, j] { runExport (j); });
}

void DrumlabAudioProcessor::runExport (const RenderJob& j)
{
    bool any = false;
    for (int p = 0; p < kParts; ++p) any = any || j.present[p];
    if (! any) { finishExport (3, {}, "Add at least one sample first"); return; }

    juce::Array<juce::File> files;
    if (! j.stems)
    {
        juce::AudioBuffer<float> mix;
        renderOffline (j, -1, mix);
        auto mc = std::make_unique<MasterChain>();
        mc->prepare (j.sr);
        const int total = mix.getNumSamples();
        for (int pos = 0; pos < total; pos += 512)
            mc->process (mix.getWritePointer (0) + pos, mix.getWritePointer (1) + pos, juce::jmin (512, total - pos), j.ms, j.bpm);
        if (! writeWav (j.target, mix, j.sr)) { finishExport (3, {}, "Could not write " + j.target.getFileName()); return; }
        files.add (j.target);
        finishExport (2, files, "Exported full track: " + j.target.getFileName());
    }
    else
    {
        j.target.createDirectory();
        for (int p = 0; p < kParts; ++p)
        {
            if (! j.present[p]) continue;
            juce::AudioBuffer<float> stem;
            renderOffline (j, p, stem);
            const auto f = j.target.getChildFile (j.baseName + "_" + juce::String (partName (p)).replace (" ", "_") + ".wav");
            if (writeWav (f, stem, j.sr)) files.add (f);
        }
        finishExport (files.isEmpty() ? 3 : 2, files,
                      files.isEmpty() ? juce::String ("Could not write stems") : juce::String (files.size()) + " stems exported to " + j.target.getFileName());
    }
}

//==============================================================================
juce::AudioProcessorEditor* DrumlabAudioProcessor::createEditor()
{
    return new DrumlabAudioProcessorEditor (*this);
}

//==============================================================================
// Humanizar y gusto de los remates
void DrumlabAudioProcessor::humanizeMain (float amount)
{
    Pattern p = getPattern (0);
    humanizePattern (p, amount, getBpm(), (juce::uint32) juce::Random::getSystemRandom().nextInt());
    setPattern (0, p);
}

juce::File DrumlabAudioProcessor::tasteFile() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TapeLab").getChildFile ("DRUMLAB").getChildFile ("fills_taste.bin");
}

void DrumlabAudioProcessor::saveFillTaste() const
{
    const auto f = tasteFile();
    f.getParentDirectory().createDirectory();
    const auto b = fillTaste.toBytes();
    f.replaceWithData (b.data(), b.size());
}

//==============================================================================
// TABBIE
std::shared_ptr<const SongAnalysis> DrumlabAudioProcessor::tabbieResult() const { const juce::ScopedLock sl (tabbieLock); return tabbieRes; }
juce::String DrumlabAudioProcessor::tabbieSongName() const { const juce::ScopedLock sl (tabbieLock); return tabbieName; }
juce::String DrumlabAudioProcessor::tabbieErrorText() const { const juce::ScopedLock sl (tabbieLock); return tabbieErr; }

void DrumlabAudioProcessor::tabbieReset()
{
    if (tabbieStateV.load() == 1) return;
    const juce::ScopedLock sl (tabbieLock);
    tabbieRes.reset(); tabbieName = {}; tabbieErr = {};
    tabbieStateV = 0;
}

void DrumlabAudioProcessor::tabbieStart (const juce::File& song)
{
    if (tabbieStateV.load() == 1) return;
    tabbieCtl.cancel = false; tabbieCtl.progress = 0.f; tabbieCtl.stage = 0;
    { const juce::ScopedLock sl (tabbieLock); tabbieRes.reset(); tabbieErr = {}; tabbieName = song.getFileNameWithoutExtension(); }
    tabbieStateV = 1;
    pool.addJob ([this, song]
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (song));
        if (rd == nullptr || rd->lengthInSamples < 1000)
        {
            { const juce::ScopedLock sl (tabbieLock); tabbieErr = "Could not read the file"; }
            tabbieStateV = 3;
            return;
        }
        SongSource src;
        src.sampleRate = rd->sampleRate;
        src.length = rd->lengthInSamples;
        juce::AudioBuffer<float> tmp ((int) juce::jmax (1u, rd->numChannels), 16384);
        const int nch = (int) rd->numChannels;
        src.read = [&] (int64_t pos, int n, float* mono, float* side)
        {
            n = juce::jmin (n, 16384);
            tmp.clear();
            if (! rd->read (&tmp, 0, n, (juce::int64) pos, true, nch > 1)) return false;
            const float* a = tmp.getReadPointer (0);
            const float* b = tmp.getReadPointer (nch > 1 ? 1 : 0);
            for (int i = 0; i < n; ++i) { mono[i] = 0.5f * (a[i] + b[i]); if (side != nullptr) side[i] = 0.5f * (a[i] - b[i]); }
            return true;
        };
        auto res = std::make_shared<SongAnalysis> (analyzeSong (src, &tabbieCtl));
        if (tabbieCtl.cancel.load()) { tabbieStateV = 0; return; }
        {
            const juce::ScopedLock sl (tabbieLock);
            if (res->ok) tabbieRes = res; else tabbieErr = juce::String (res->error);
        }
        tabbieStateV = res->ok ? 2 : 3;
    });
}

juce::String DrumlabAudioProcessor::tabbieApply (int mode, bool aiSound, int genre)
{
    auto r = tabbieResult();
    if (r == nullptr || ! r->ok) return "No song analysed";

    bool present[kParts];
    for (int p = 0; p < kParts; ++p) present[p] = bank.has (p);
    const bool clear = r->drumEvidence >= 0.35f;          // si no hay una bateria clara, los rasgos por parte serian de la mezcla entera

    Pattern pat;
    Pattern fillPat; int fillStart = 24; bool gotFill = false;
    if (mode == 0)                                         // recrear
    {
        pat = r->groove;
        if (r->nFills > 0) { fillPat = r->fills[0]; fillStart = r->fillStart[0]; gotFill = true; }
    }
    else                                                   // inspirarse: ritmo nuevo del mismo caracter
    {
        const int style = r->density < 0.06f ? 0 : (r->density < 0.12f ? 1 : 2);
        bool ok = false;
        if (brain.isReady()) ok = brain.generate (genre, style, 0.6f, present, pat);
        if (! ok) pat = r->groove;
        humanizePattern (pat, juce::jlimit (0.15f, 0.7f, r->humanMs / 25.f), r->bpm, (juce::uint32) juce::Random::getSystemRandom().nextInt());
        pat.swing = r->swing;
    }
    if (! gotFill)                                         // sin remate detectado: se genera uno con el ritmo y el tempo de la cancion
    {
        FillOption opts[3];
        generateFills (pat, genre, r->bpm, present, fillTaste, 0, (juce::uint32) juce::Random::getSystemRandom().nextInt(), opts);
        if (opts[1].valid) { fillPat = opts[1].pat; fillStart = opts[1].start; gotFill = true; }
    }
    setPattern (0, pat);
    if (auto* sw = apvts.getParameter ("swing")) sw->setValueNotifyingHost (sw->convertTo0to1 (pat.swing * 100.f));
    if (gotFill) setCurrentFill (fillPat, fillStart); else clearCurrentFill();

    auto setReal = [this] (const juce::String& id, float v)
    {
        if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
    };
    if (clear)
    {
        for (int p = 0; p < kParts; ++p)
        {
            const auto fx = traitsToPartFx (p, r->part[p], *r);
            for (int i = 0; i < kPartFxN; ++i) setReal (partFxId (p, i), fx.v[i] * partFxScale (i));
        }
        const auto ms = traitsToMaster (*r);
        for (int i = 0; i < kMasterN; ++i) setReal (masterId (i), ms.v[i] * masterScale (i));
    }

    if (aiSound && clear)
    {
        const juce::uint32 seed = (juce::uint32) juce::Random::getSystemRandom().nextInt();
        auto tr = std::make_shared<std::array<PartTraits, kParts>>();
        for (int p = 0; p < kParts; ++p) (*tr)[(size_t) p] = r->part[p];
        const double sr = fs;
        for (int p = 0; p < kParts; ++p)
            if ((*tr)[(size_t) p].hits >= 6.f)
            {
                apvts.state.setProperty ("src" + juce::String (p), 3, nullptr);
                pool.addJob ([this, p, tr, seed, sr] { if (auto smp = synthPartFromTraits (p, (*tr)[(size_t) p], seed, sr)) bank.set (p, smp); });
            }
        juce::MemoryBlock mb (tr->data(), sizeof (PartTraits) * (size_t) kParts);
        apvts.state.setProperty ("aiTraits", mb.toBase64Encoding(), nullptr);
        apvts.state.setProperty ("aiSeed", (int) seed, nullptr);
    }
    return clear ? juce::String() : juce::String ("weak");
}

bool DrumlabAudioProcessor::exportMidi (const juce::File& target, bool withFill)
{
    Pattern fp; int fs0 = 24;
    const bool has = getCurrentFill (fp, fs0);
    const Pattern pat = getPattern (0);
    fp.swing = pat.swing;
    return writeDrumMidi (target, pat, (withFill && has) ? &fp : nullptr, getBpm(), 4);
}

void DrumlabAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    rack.saveStates (apvts.state);
    auto state = apvts.copyState();
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void DrumlabAudioProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    auto& st = apvts.state;

    juce::MemoryBlock mb;
    if (mb.fromBase64Encoding (st.getProperty ("pattern").toString()) && mb.getSize() == sizeof (Pattern))
    {
        Pattern p;
        std::memcpy (&p, mb.getData(), sizeof (Pattern));
        const juce::SpinLock::ScopedLockType sl (patLock);
        patterns[0] = p;
        ++patVersion;
    }

    bool needSynth = false;
    for (int p = 0; p < kParts; ++p)
    {
        const int src = (int) st.getProperty ("src" + juce::String (p), 0);
        if (src == 2)
        {
            const juce::File f (st.getProperty ("path" + juce::String (p)).toString());
            if (f.existsAsFile()) loadAsync (p, f);
        }
        else if (src == 1) needSynth = true;
    }
    {   // kit generado por TABBIE ("sonido IA"): se vuelve a sintetizar con los mismos rasgos
        juce::MemoryBlock tb;
        if (tb.fromBase64Encoding (st.getProperty ("aiTraits").toString()) && tb.getSize() == sizeof (PartTraits) * (size_t) kParts)
        {
            auto tr = std::make_shared<std::array<PartTraits, kParts>>();
            std::memcpy (tr->data(), tb.getData(), tb.getSize());
            const juce::uint32 seed = (juce::uint32) (int) st.getProperty ("aiSeed", 1);
            const double sr = fs;
            for (int p = 0; p < kParts; ++p)
                if ((int) st.getProperty ("src" + juce::String (p), 0) == 3)
                    pool.addJob ([this, p, tr, seed, sr] { if (auto smp = synthPartFromTraits (p, (*tr)[(size_t) p], seed, sr)) bank.set (p, smp); });
        }
    }
    if (needSynth) synthAsync ((int) st.getProperty ("kitStyle", 0), (juce::uint32) (int) st.getProperty ("kitSeed", 1));
    rack.restoreStates (st);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DrumlabAudioProcessor();
}
