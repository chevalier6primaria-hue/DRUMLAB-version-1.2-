#pragma once
#include "Common.h"

namespace dl
{
// Banco de samples seguro para el hilo de audio:
//  - el hilo de audio SOLO lee punteros crudos (atomicos), sin bloqueos ni asignaciones;
//  - los samples reemplazados se conservan 10 s en una lista de "basura" y se liberan en el hilo de interfaz.
class SampleBank
{
public:
    SampleBank() { for (auto& r : raw) r.store (nullptr); }

    void set (int part, std::shared_ptr<Sample> s);
    void clear (int part) { set (part, nullptr); }

    const Sample* getRaw (int part) const { return raw[(size_t) part].load (std::memory_order_acquire); }   // hilo de audio
    bool has (int part) const { return getRaw (part) != nullptr; }
    std::shared_ptr<Sample> getOwned (int part) const;
    juce::String getName (int part) const;
    int  version() const { return ver.load(); }
    void collectGarbage();

private:
    struct Retired { std::shared_ptr<Sample> s; juce::uint32 t; };
    std::array<std::atomic<const Sample*>, kParts> raw;
    std::array<std::shared_ptr<Sample>, kParts> owned;
    std::vector<Retired> retired;
    mutable juce::CriticalSection lock;
    std::atomic<int> ver { 0 };
};

// Reconoce la parte de la bateria por el nombre del archivo y sus 2 carpetas superiores. -1 = no reconocida.
int detectPart (const juce::File& f);

// Decodifica .wav / .mp3 / .aif / .flac / .ogg (hilo de trabajo, nunca el de audio). nullptr si falla.
std::shared_ptr<Sample> loadSampleFile (const juce::File& f, double maxSeconds = 6.0);
}
