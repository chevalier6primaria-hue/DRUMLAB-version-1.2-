#pragma once
#include "Common.h"
#include <functional>
#include <string>
#include <type_traits>

namespace dl
{
// ---------------------------------------------------------------------------------------------
// TABBIE: analiza una cancion y entiende como suena su bateria.
//
// Como lo hace (procesamiento de senal + reglas, sin servidores ni modelos externos):
//  1. Lee el audio en bloques (no guarda la cancion en memoria: solo envolventes de 1 ms por banda).
//  2. Detecta golpes por banda (grave / cuerpo de caja y toms / ruido de caja / platillos) y los clasifica por parte.
//  3. Calcula el tempo y la rejilla de semicorcheas que mejor encaja con los golpes.
//  4. Mide por parte: velocidad de ataque, duracion, EQ, compresion, saturacion, tono y brillo.
//  5. Estima efectos de la mezcla: reverb (cola de caja/toms), delay (ecos a la rejilla), ancho estereo, nivel.
//  6. Reconstruye el patron mas repetido (groove) y los compases que se salen de el al final de las frases (remates).
//
// drumEvidence (0..1) dice cuanto parece una bateria real: golpes alineados a la rejilla, bombo y caja en lugares
// distintos y un patron que se repite. Con una guitarra rasgueada sale bajo y la interfaz lo avisa.
// ---------------------------------------------------------------------------------------------
struct PartTraits                      // solo floats: se puede copiar con memcpy / guardar en el proyecto
{
    float hits = 0.f;                  // golpes detectados
    float attackMs = 0.f;              // subida 10% -> 90%
    float decayMs = 0.f;               // tiempo en caer 20 dB
    float lowDb = 0.f, midDb = 0.f, highDb = 0.f;     // EQ estimada (dB de ajuste respecto a un sonido "neutro" de esa parte)
    float comp = 0.f;                  // 0..1 (poca variacion de nivel = mas compresion)
    float sat = 0.f;                   // 0..1
    float pitchHz = 0.f;               // tono dominante (bombo, toms, caja)
    float noiseMix = 0.f;              // 0 tonal .. 1 ruido
    float brightness = 0.f;            // 0 oscuro .. 1 brillante
    float levelDb = -60.f;             // nivel tipico del golpe
};
static_assert (std::is_trivially_copyable<PartTraits>::value, "PartTraits debe poder copiarse con memcpy");

struct SongAnalysis
{
    bool ok = false;
    std::string error;
    double bpm = 120.0, seconds = 0.0;
    float drumEvidence = 0.f;          // 0..1 (>= 0.6 bateria clara, 0.35..0.6 posible, < 0.35 no hay bateria clara)
    float classDistinct = 0.f;         // 0..1: cuanto suenan DISTINTO bombo, caja y hat (en una mezcla suenan todos igual)
    int fillsDetected = 0, windows = 0, eventsTotal = 0;
    float swing = 0.f;                 // 0..1 (escala del patron)
    float humanMs = 0.f;               // desviacion de tiempo de kick/caja respecto a la rejilla
    float density = 0.f, avgVel = 0.f;
    float reverb = 0.f, delay = 0.f, busComp = 0.f, busSat = 0.f, width = 1.f, loudDb = -18.f;
    PartTraits part[kParts];
    Pattern groove;                    // patron de 2 compases que mas se repite
    Pattern fills[3];                  // groove con el remate detectado en los ultimos pasos
    int fillStart[3] { 24, 24, 24 };
    int nFills = 0;
};

struct SongSource
{
    double sampleRate = 44100.0;
    int64_t length = 0;
    // Lee n muestras desde pos: mono = (L+R)/2 y side = (L-R)/2 (side puede ser nullptr). false = error.
    std::function<bool (int64_t pos, int n, float* mono, float* side)> read;
};

struct AnalysisControl
{
    std::atomic<float> progress { 0.f };      // 0..1
    std::atomic<int>   stage { 0 };           // 0 leyendo, 1 golpes, 2 tempo, 3 patron, 4 sonido
    std::atomic<bool>  cancel { false };
};

SongAnalysis analyzeSong (const SongSource& src, AnalysisControl* ctl);

// Ajustes por parte para PartFxBank / motor a partir de lo que se entendio de la cancion.
PartFxSettings traitsToPartFx (int part, const PartTraits& t, const SongAnalysis& a);
MasterSettings traitsToMaster (const SongAnalysis& a);
}
