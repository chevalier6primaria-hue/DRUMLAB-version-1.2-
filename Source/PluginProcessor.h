#pragma once
#include <JuceHeader.h>
#include "Common.h"
#include "SampleBank.h"
#include "DrumEngine.h"
#include "MasterChain.h"
#include "DrumBrain.h"
#include "PartFx.h"
#include "FxRack.h"
#include "FillEngine.h"
#include "SongAnalyzer.h"
#include "TabbieKit.h"
#include "DrumMidi.h"

class DrumlabAudioProcessor : public juce::AudioProcessor, private juce::Timer, private juce::AsyncUpdater
{
public:
    DrumlabAudioProcessor();
    ~DrumlabAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "DRUMLAB"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    dl::SampleBank bank;
    dl::DrumEngine engine;       // publico: la interfaz lee engine.hit para animar
    dl::DrumBrain  brain;

    // ---- kit ----
    void assignFile (int part, const juce::File& f);
    void clearPart (int part);
    void clearKit();
    void defaultKit (int genre);               // sintetiza un kit nuevo por genero
    juce::String partLabel (int part) const;

    // ---- patrones: 0 = actual, 1..3 = opciones A/B/C ----
    dl::Pattern getPattern (int slot) const;
    void setPattern (int slot, const dl::Pattern& p);
    std::atomic<int> auditionOpt { -1 };       // -1 nada, 0..2 opciones de ritmo, 3..5 opciones de remate, dl::kAuditionMain = patron actual
    std::atomic<float> playStep { -1.f };
    std::atomic<float> outLevel { 0.f };
    std::atomic<float> hostBpm { -1.f };
    void triggerFromUI (int part, float vel);
    double getBpm() const;

    // ---- humanizar / remates ----
    void humanizeMain (float amount);                       // variaciones de fuerza y tiempo del patron actual
    dl::FillTaste fillTaste;                                // gusto aprendido de los remates (se guarda en disco)
    void saveFillTaste() const;
    void setCurrentFill (const dl::Pattern& p, int start) { const juce::SpinLock::ScopedLockType sl (patLock); currentFill = p; currentFillStart = start; hasFill = true; }
    void clearCurrentFill() { const juce::SpinLock::ScopedLockType sl (patLock); hasFill = false; }
    bool getCurrentFill (dl::Pattern& p, int& start) const { const juce::SpinLock::ScopedLockType sl (patLock); p = currentFill; start = currentFillStart; return hasFill; }

    // ---- TABBIE: analiza una cancion y entiende su bateria ----
    void tabbieStart (const juce::File& song);              // analiza en segundo plano
    void tabbieCancel() { tabbieCtl.cancel = true; }
    void tabbieReset();
    int  tabbieState() const { return tabbieStateV.load(); }   // 0 libre, 1 analizando, 2 listo, 3 error
    float tabbieProgress() const { return tabbieCtl.progress.load(); }
    int  tabbieStage() const { return tabbieCtl.stage.load(); }
    std::shared_ptr<const dl::SongAnalysis> tabbieResult() const;
    juce::String tabbieSongName() const;
    juce::String tabbieErrorText() const;
    // mode: 0 = recrear la bateria y los remates de la cancion, 1 = inspirarse. aiSound: sintetiza un kit parecido al de la cancion.
    juce::String tabbieApply (int mode, bool aiSound, int genre);
    bool exportMidi (const juce::File& target, bool withFill);

    // ---- masterizacion ----
    dl::MasterSettings readMaster() const;
    void autoMaster();                         // analiza el patron y aplica el master del genero
    int  getMasterRevision() const { return masterRev.load(); }

    // ---- efectos por parte (IA de cadenas) ----
    dl::PartFxSettings readPartFx (int part) const;
    void generatePartChain (int genre, int partMask, int variation = 0);   // IA: cadena segun genero + analisis de los samples
    int  getChainRevision() const { return chainRev.load(); }

    // ---- AVANZADO: plugins propios alojados (xQUILER, TAPERMATE, FRAGATIME, XPACEVERB) ----
    FxRack rack;

    // ---- exportacion ----
    struct ExportRequest { int bars = 4; bool stems = false; bool withFill = false; juce::File target; juce::String baseName; };
    void startExport (const ExportRequest& rq);
    int  getExportStatus() const { return exportStatus.load(); }      // 0 libre, 1 trabajando, 2 listo, 3 error
    int  getExportSerial() const { return exportSerial.load(); }
    juce::String getExportMessage() const;
    juce::Array<juce::File> getExportFiles() const;

private:
    struct RenderJob
    {
        dl::Pattern pat, fillPat;
        int fillStart = 24;
        bool useFill = false, fillValid = false;
        float vol[dl::kParts] {}, pan[dl::kParts] {}, tune[dl::kParts] {};
        bool present[dl::kParts] {};
        dl::PartFxSettings pfx[dl::kParts];
        double bpm = 120.0, sr = 44100.0;
        int bars = 4, genre = 0;
        bool stems = false;
        dl::MasterSettings ms;
        juce::File target;
        juce::String baseName;
    };

    RenderJob snapshot (int bars) const;
    void renderOffline (const RenderJob& j, int onlyPart, juce::AudioBuffer<float>& out);
    void runExport (const RenderJob& j);
    void runAutoMaster (const RenderJob& j);
    void finishExport (int status, const juce::Array<juce::File>& files, const juce::String& msg);
    bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr);
    void loadAsync (int part, const juce::File& f);
    void synthAsync (int style, juce::uint32 seed);

    void timerCallback() override { bank.collectGarbage(); }
    void handleAsyncUpdate() override;

    double fs = 44100.0;
    dl::MasterChain master;
    std::atomic<float> *pVol[dl::kParts] {}, *pPan[dl::kParts] {}, *pTune[dl::kParts] {}, *pM[dl::kMasterN] {};
    std::atomic<float> *pSeq = nullptr, *pSwing = nullptr, *pGenre = nullptr;

    // patrones (copia local para el hilo de audio, sin bloqueos)
    mutable juce::SpinLock patLock;
    dl::Pattern patterns[dl::kPatSlots], localPat[dl::kPatSlots];
    dl::Pattern currentFill;
    int currentFillStart = 24;
    bool hasFill = false;

    // TABBIE
    dl::AnalysisControl tabbieCtl;
    std::atomic<int> tabbieStateV { 0 };
    mutable juce::CriticalSection tabbieLock;
    std::shared_ptr<const dl::SongAnalysis> tabbieRes;
    juce::String tabbieName, tabbieErr;
    juce::File tasteFile() const;
    std::atomic<int> patVersion { 0 };
    int seenPatVersion = -1, lastAud = -1;
    double audPpq = 0.0;

    // eventos del bloque (pre-asignados)
    static constexpr int kMaxEv = 512;
    dl::DrumEngine::Event ev[kMaxEv], evChunk[kMaxEv];

    // efectos por parte (buffers pre-asignados)
    dl::PartFxBank partFx;
    std::atomic<float>* pFx[dl::kParts][dl::kPartFxN] {};
    std::atomic<float>* pByp[FxRack::kSlots] {};
    float pbL[dl::kParts][dl::PartFxBank::kChunk] {}, pbR[dl::kParts][dl::PartFxBank::kChunk] {};
    float* pLp[dl::kParts] {};
    float* pRp[dl::kParts] {};
    dl::PartFxSettings pendingPart[dl::kParts];
    std::atomic<int> pendingMask { 0 }, chainRev { 0 };
    std::atomic<bool> masterPending { false };
    juce::AbstractFifo uiFifo { 64 };
    int uiBuf[64] {};

    // master automatico
    juce::CriticalSection pendingLock;
    dl::MasterSettings pendingMaster;
    std::atomic<int> masterRev { 0 };

    // exportacion
    std::atomic<int> exportStatus { 0 }, exportSerial { 0 };
    mutable juce::CriticalSection exportLock;
    juce::Array<juce::File> exportFiles;
    juce::String exportMsg;

    juce::ThreadPool pool { 2 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumlabAudioProcessor)
};
