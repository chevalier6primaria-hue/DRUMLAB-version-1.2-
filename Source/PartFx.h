#pragma once
#include "Common.h"

namespace dl
{
// Cadena de efectos independiente para cada parte de la bateria (kick, snare, clap, hats...):
// filtro -> EQ de 3 bandas -> punch (transitorios) -> saturacion -> compresor -> envios a reverb / delay compartidos.
// Todo pre-asignado: process() no reserva memoria. Las partes sin cambios (neutras) se saltan para ahorrar CPU.
class PartFxBank
{
public:
    static constexpr int kChunk = 512;

    void prepare (double sampleRate);
    void reset();

    // partL/partR: buffers por parte (n <= kChunk). SUMA el resultado procesado en outL/outR.
    void process (float* const* partL, float* const* partR, int n, const PartFxSettings* s, const bool* hasSample,
                  float* outL, float* outR, double bpm);

    static bool isNeutral (const PartFxSettings& s);

private:
    struct Biquad
    {
        float b0 = 1.f, b1 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f, z1 = 0.f, z2 = 0.f;
        float run (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void set (double B0, double B1, double B2, double A0, double A1, double A2)
        { b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0); a1 = (float) (A1 / A0); a2 = (float) (A2 / A0); }
        void lowShelf (double fs, double f, double dB);
        void highShelf (double fs, double f, double dB);
        void peak (double fs, double f, double Q, double dB);
        void lowpass (double fs, double f, double Q);
        void highpass (double fs, double f, double Q);
    };

    struct Chain
    {
        Biquad lo[2], mi[2], hi[2], flt[2];
        PartFxSettings last;
        bool init = false;
        int fmode = 0;                                   // -1 pasa-bajos, 0 apagado, +1 pasa-altos
        float envF = 0.f, envS = 0.f, envC = 0.f, gain = 1.f;
    };

    double fs = 44100.0;
    std::array<Chain, kParts> chains;
    float busL[kChunk] {}, busR[kChunk] {}, dbL[kChunk] {}, dbR[kChunk] {};
    std::vector<float> dlyL, dlyR;
    int dlySize = 0, dlyW = 0;
    float dlySm = 0.f, dlpL = 0.f, dlpR = 0.f;
    juce::Reverb reverb;
};

// ---------- IA de cadenas de efectos ----------
struct SampleTraits { bool valid = false; float lowRatio = 0.5f, highRatio = 0.1f; };

SampleTraits analyzeTraits (const Sample* s);                                   // reparto de energia grave / aguda del sample
PartFxSettings generateChain (int genre, int part, const SampleTraits& t, int variation = 0);   // cadena segun genero + analisis del sample
}
