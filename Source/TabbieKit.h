#pragma once
#include "Common.h"
#include "SongAnalyzer.h"

namespace dl
{
// "Sonido IA": sintetiza una parte de la bateria con los rasgos medidos en la cancion
// (tono, duracion, ataque, brillo, ruido, saturacion). Es una aproximacion: no copia el audio de la cancion.
std::shared_ptr<Sample> synthPartFromTraits (int part, const PartTraits& t, uint32_t seed, double sampleRate);
}
