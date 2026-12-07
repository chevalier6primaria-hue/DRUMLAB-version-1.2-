#pragma once
#include "Common.h"

namespace dl
{
// Cadena de masterizacion: EQ 3 bandas -> compresor -> saturacion -> ancho estereo -> delay -> reverb -> limitador.
// Todo pre-asignado en prepare(); process() no reserva memoria.
class MasterChain
{
public:
    void prepare (double sampleRate);
    void reset();
    void process (float* L, float* R, int n, const MasterSettings& s, double bpm);

private:
    struct Biquad
    {
        float b0 = 1.f, b1 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f, z1 = 0.f, z2 = 0.f;
        float run (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void set (double b0_, double b1_, double b2_, double a0, double a1_, double a2_)
        {
            b0 = (float) (b0_ / a0); b1 = (float) (b1_ / a0); b2 = (float) (b2_ / a0);
            a1 = (float) (a1_ / a0); a2 = (float) (a2_ / a0);
        }
        void lowShelf (double fs, double f, double dB);
        void highShelf (double fs, double f, double dB);
        void peak (double fs, double f, double Q, double dB);
    };

    double fs = 44100.0;
    Biquad lo[2], mi[2], hi[2];
    float lastLo = 999.f, lastMi = 999.f, lastHi = 999.f;
    float env = 0.f, gainSm = 1.f, limG = 1.f, widthSm = 1.f, loudSm = 1.f;
    std::vector<float> dlyL, dlyR;
    int dlySize = 0, dlyW = 0;
    float dlySm = 0.f, dlpL = 0.f, dlpR = 0.f;
    juce::Reverb reverb;
};
}
