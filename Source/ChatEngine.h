#pragma once
#include "Common.h"

namespace dl
{
struct ChatResult
{
    MasterSettings target;        // ajustes resultantes de la masterizacion
    juce::String reply;           // respuesta para mostrar en el chat
    bool understood = false;
    bool wantsReset = false;      // "vuelve al automatico" -> el procesador ejecuta AUTO MASTER
};

// "IA" de masterizacion 100% local: entiende espanol e ingles mediante un diccionario de ~200 raices
// de palabras (brillo, graves, punch, lofi, ancho, reverb...), intensidad (muy, poco, mucho...) y
// direccion (mas, menos, sin, quita...). No usa internet ni un modelo de lenguaje.
ChatResult chatInterpret (const juce::String& text, const MasterSettings& current, bool defaultSpanish = false);
}
