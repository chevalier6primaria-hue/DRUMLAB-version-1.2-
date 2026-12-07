#pragma once
#include "Common.h"

namespace dl
{
// Samples por defecto: se sintetizan por codigo (sin archivos, sin licencias, ~1 MB en total).
// style: 0 TRAP (808), 1 ACUSTICO, 2 ELECTRO (909), 3 LOFI. El seed da variaciones distintas en cada "sugerencia".
std::shared_ptr<Sample> synthPart (int part, int style, uint32_t seed, double sampleRate);
int genreKitStyle (int genre);
const char* kitStyleName (int style);
}
