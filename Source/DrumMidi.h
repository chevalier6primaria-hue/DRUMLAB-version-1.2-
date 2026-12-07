#pragma once
#include "Common.h"

namespace dl
{
// Exporta el patron (y, si se pide, el remate al final) como archivo MIDI estandar (mapa GM) para arrastrar a FL Studio.
// loops = cuantas veces se repite el patron de 2 compases; el ultimo ciclo usa el remate si fill != nullptr.
bool writeDrumMidi (const juce::File& target, const Pattern& groove, const Pattern* fill, double bpm, int loops);
}
