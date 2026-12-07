#pragma once
#include "Common.h"

namespace dl
{
// Red neuronal ligera (MLP 17 -> 48 -> 512, ~25 mil pesos, ~100 KB) que genera patrones de bateria por genero.
//  - Salidas: probabilidad de golpe y velocity para cada parte x 32 pasos (2 compases).
//  - Se entrena la primera vez (segundo plano, pocos segundos) con patrones semilla de cada genero + variaciones
//    de 3 estilos (A recto, B groove, C cargado). El modelo se guarda en %APPDATA%\TapeLab\DRUMLAB.
//  - Aprende de tus decisiones: USE (te gusta) y NOPE (no te gusta) reentrenan la red localmente.
class DrumBrain
{
public:
    static constexpr int kIn = 17, kHid = 48, kHalf = kParts * kSteps, kOut = 2 * kHalf;

    DrumBrain() = default;
    ~DrumBrain();

    void start();                               // carga el modelo o lo entrena en segundo plano
    bool  isReady() const { return ready.load(); }
    float progress() const { return prog.load(); }

    // style: 0 recto, 1 groove, 2 cargado. present[p] = la parte tiene sample. creativity 0..1.
    bool generate (int genre, int style, float creativity, const bool* present, Pattern& out);
    void feedback (int genre, int style, const Pattern& pat, bool like);
    int  numFeedback() const;
    void resetModel();

private:
    struct Net { float w1[kHid][kIn]; float b1[kHid]; float w2[kOut][kHid]; float b2[kOut]; };
    struct Target { float on[kHalf]; float vel[kHalf]; };
    struct Fb { int genre, style; Target t; bool like; };
    struct TS { float x[kIn]; Target t; float w; bool dislike; };

    static void forward (const Net& n, const float* x, float* h, float* z);
    static void makeInput (int genre, int style, const float* noise, float* x);
    static void buildTarget (int genre, int style, juce::Random& r, Target& t);
    void initNet (Net& n);
    void train (Net& n, std::vector<TS>& data, int epochs, bool report);
    void bootstrap();
    void trainFeedbackJob();
    TS makeFbSample (const Net& n, const Fb& f) const;
    juce::File modelFile() const;
    void save();
    bool load();

    Net net {};
    std::vector<Fb> replay;
    mutable juce::CriticalSection lock;
    std::atomic<bool> ready { false }, started { false };
    std::atomic<float> prog { 0.f };
    juce::Random rng { 424242 };
    juce::ThreadPool pool { 1 };
};
}
