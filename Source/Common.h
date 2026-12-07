#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace dl
{
constexpr int kParts = 8, kSteps = 32, kGenres = 10, kOptions = 3;
constexpr int kPatSlots = 7;          // 0 = patron actual, 1..3 = opciones de ritmo A/B/C, 4..6 = opciones de remate A/B/C
constexpr int kAuditionMain = 9;      // codigo de audicion: reproduce el patron actual con el reloj interno

enum Part { Kick = 0, Snare, Clap, HiHat, OpenHat, Tom, Cymbal, Perc };

inline const char* partName (int p)
{
    static const char* n[kParts] { "KICK", "SNARE", "CLAP", "HI-HAT", "OPEN HAT", "TOM", "CYMBAL", "PERC" };
    return n[juce::jlimit (0, kParts - 1, p)];
}
inline const char* partShort (int p)
{
    static const char* n[kParts] { "KICK", "SNARE", "CLAP", "HAT", "OPEN", "TOM", "CYMB", "PERC" };
    return n[juce::jlimit (0, kParts - 1, p)];
}
inline const char* genreName (int g)
{
    static const char* n[kGenres] { "TRAP", "INDIE ROCK", "POP", "ELECTRONIC", "R&B", "FOLK", "HIP-HOP", "REGGAETON", "DNB", "LO-FI" };
    return n[juce::jlimit (0, kGenres - 1, g)];
}

// Notas MIDI (mapa GM) -> parte de la bateria
inline int noteToPart (int note)
{
    switch (note)
    {
        case 35: case 36: return Kick;
        case 38: case 40: return Snare;
        case 39: return Clap;
        case 42: case 44: return HiHat;
        case 46: return OpenHat;
        case 41: case 43: case 45: case 47: case 48: case 50: return Tom;
        case 49: case 51: case 52: case 55: case 57: return Cymbal;
        case 37: case 54: case 56: case 69: case 70: case 75: case 76: case 77: return Perc;
        default: return -1;
    }
}

// Patron de 2 compases (32 semicorcheas). vel 0 = sin golpe. micro en 1/24 de semicorchea.
struct Pattern
{
    uint8_t vel[kParts][kSteps] {};
    int8_t  micro[kParts][kSteps] {};
    float   swing = 0.f;
};

struct Sample
{
    juce::AudioBuffer<float> buf;      // siempre estereo
    double rate = 44100.0;
    int frames = 0;
    juce::String name;
};

// ---- Ajustes de masterizacion (en unidades "de dsp") ----
enum Master { mLow = 0, mMid, mHigh, mComp, mPunch, mSat, mWidth, mVerb, mDelay, mLoud, mOut, kMasterN };

struct MasterSettings
{
    float v[kMasterN] { 0.f, 0.f, 0.f, 0.3f, 0.4f, 0.1f, 1.f, 0.1f, 0.05f, 0.4f, 0.f };
};

inline const char* masterId (int i)
{
    static const char* n[kMasterN] { "m_low", "m_mid", "m_high", "m_comp", "m_punch", "m_sat", "m_width", "m_verb", "m_delay", "m_loud", "m_out" };
    return n[i];
}
inline const char* masterLabel (int i)
{
    static const char* n[kMasterN] { "LOW", "MID", "HIGH", "COMP", "PUNCH", "SAT", "WIDTH", "VERB", "DELAY", "LOUD", "OUT" };
    return n[i];
}
// factor entre unidad dsp y unidad del parametro (porcentaje)
inline float masterScale (int i)
{
    static const float s[kMasterN] { 1.f, 1.f, 1.f, 100.f, 100.f, 100.f, 100.f, 100.f, 100.f, 100.f, 1.f };
    return s[i];
}
inline void masterRange (int i, float& lo, float& hi)
{
    if (i <= mHigh)       { lo = -12.f; hi = 12.f; }
    else if (i == mWidth) { lo = 0.f;   hi = 1.5f; }
    else if (i == mOut)   { lo = -12.f; hi = 6.f; }
    else                  { lo = 0.f;   hi = 1.f; }
}

// ---- Efectos por parte de la bateria (cada parte tiene su propia cadena antes del master) ----
enum PartFx { pfLow = 0, pfMid, pfHigh, pfComp, pfSat, pfFilter, pfPunch, pfRev, pfDly, pfAttack, pfLength, kPartFxN };
constexpr int kPartFxCore = pfDly + 1;      // los 9 primeros los procesa PartFxBank; ATTACK y LENGTH los aplica el motor de la bateria

struct PartFxSettings
{
    float v[kPartFxN] {};     // low/mid/high en dB; comp/sat/rev/dly 0..1; filter y punch -1..1
};

inline const char* partFxLabel (int i)
{
    static const char* n[kPartFxN] { "LOW", "MID", "HIGH", "COMP", "SAT", "FILTER", "PUNCH", "REVERB", "DELAY", "ATTACK", "LENGTH" };
    return n[i];
}
inline const char* partFxSuffix (int i)
{
    static const char* n[kPartFxN] { "low", "mid", "high", "comp", "sat", "filt", "punch", "rev", "dly", "atk", "len" };
    return n[i];
}
inline juce::String partFxId (int part, int i) { return "fx" + juce::String (part) + "_" + partFxSuffix (i); }
inline float partFxScale (int i)
{
    static const float s[kPartFxN] { 1.f, 1.f, 1.f, 100.f, 100.f, 100.f, 100.f, 100.f, 100.f, 100.f, 100.f };
    return s[i];
}
inline void partFxRange (int i, float& lo, float& hi)
{
    if (i <= pfHigh)                       { lo = -12.f; hi = 12.f; }
    else if (i == pfFilter || i == pfPunch || i == pfAttack) { lo = -1.f;  hi = 1.f; }
    else                                    { lo = 0.f;   hi = 1.f; }
}
} // namespace dl
