#pragma once
#include "Common.h"

namespace dl
{
// ---------------------------------------------------------------------------------------------
// REMATES (fills). Un remate reemplaza los ultimos 4, 8 o 16 pasos del patron (1 pulso, 2 pulsos o 1 compas).
//
// Cada remate se describe con 6 rasgos medibles (0..1):
//   density  cuantos pasos de la zona suenan        tom    cuanto se reparte entre toms y caja
//   cresc    0 = baja de fuerza, 1 = sube de fuerza  synco  cuanto cae en contratiempos
//   roll     redobles de semicorcheas seguidas       crash  termina con platillo en el tiempo 1
//
// La velocidad de cada golpe mueve tambien el tono (ver DrumEngine::trigger): un redoble de toms que sube de fuerza
// sube de tono y uno que baja se vuelve mas grave, igual que cuando un baterista golpea mas duro o mas suave.
//
// Que aprende: tu gusto = un desplazamiento (delta) sobre el punto de partida de cada genero. USAR acerca el
// desplazamiento a los rasgos de ese remate; NO lo aleja. Se guarda en %APPDATA%\TapeLab\DRUMLAB\fills_taste.bin.
// ---------------------------------------------------------------------------------------------
struct FillTraits
{
    static constexpr int kN = 6;
    float v[kN] { 0.5f, 0.4f, 0.5f, 0.4f, 0.2f, 0.5f };
};
enum FillTrait { ftDensity = 0, ftTom, ftCresc, ftSynco, ftRoll, ftCrash };

struct FillTaste
{
    float delta[FillTraits::kN] {};
    int votes = 0;

    std::vector<uint8_t> toBytes() const;
    bool fromBytes (const uint8_t* d, size_t n);
};

struct FillOption
{
    Pattern pat;                 // patron completo con el remate ya aplicado
    int start = 24, len = 8;     // zona del remate (paso inicial y largo)
    FillTraits traits;           // rasgos MEDIDOS del remate generado
    char name[40] {};
    bool valid = false;
};

// Punto de partida del genero + tu gusto aprendido (lo que se intenta generar).
FillTraits effectiveTraits (int genre, const FillTaste& taste);
// Mide los rasgos de la zona [start, 32) de un patron.
FillTraits measureFill (const Pattern& p, int start);
// Largo recomendado segun el tempo (4, 8 o 16 pasos).
int autoFillLength (double bpm);
// Genera 3 opciones (A simple, B media, C cargada) a partir del patron base, adaptadas a BPM, genero y partes disponibles.
void generateFills (const Pattern& base, int genre, double bpm, const bool* present, const FillTaste& taste,
                    int lenSteps, uint32_t seed, FillOption out[3]);
// Aprende de una decision del usuario: like = lo uso / no like = lo descarto.
void learnFill (FillTaste& taste, int genre, const FillTraits& measured, bool like);

// Humanizar: variaciones de fuerza y de tiempo con el caracter de un baterista (amount 0..1).
void humanizePattern (Pattern& p, float amount, double bpm, uint32_t seed);

// Aplica el remate de `fill` (desde `start`) sobre `base`. Util para exportar groove + remate.
Pattern applyFillTail (const Pattern& base, const Pattern& fill, int start);
}
