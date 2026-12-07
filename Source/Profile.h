#pragma once
#include <JuceHeader.h>

// Perfil del usuario, guardado UNA vez por instalacion (todas las instancias y proyectos lo comparten):
// %APPDATA%\TapeLab\DRUMLAB\profile.xml
struct Profile
{
    bool done = false;          // false = primera vez -> se muestra la pantalla de inicio
    juce::String name;
    int genre = 0;              // genero favorito (indice de dl::genreName)
    int lang = 0;               // 0 ingles, 1 espanol
    float scale = 1.f;          // tamano de la ventana: 0.5 .. 2.0 (50% .. 200%)
    juce::StringArray extraFolders;   // carpetas VST3 extra para la pestana AVANZADO

    Profile() { load(); }
    static juce::File file();
    void load();
    void save() const;
};
