#pragma once
#include "Palette.h"
#include "Profile.h"
#include "Strings.h"
#include "Common.h"

// Pantalla de inicio futurista (primera vez o al editar el perfil): arranque tipo terminal, rejilla en
// perspectiva, anillos giratorios y particulas. Pide nombre, genero favorito e idioma; al pulsar ENTRAR
// los anillos explotan y un "iris" circular revela el plugin.
class IntroOverlay : public juce::Component, private juce::Timer
{
public:
    IntroOverlay (Profile& p, bool firstRun, std::function<void()> onDone);
    ~IntroOverlay() override { stopTimer(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void enter();
    juce::String T (S id) const { return tr (id, profile.lang); }

    Profile& profile;
    bool first;
    std::function<void()> done;
    juce::TextEditor nameEdit;
    juce::TextButton enterBtn;
    juce::Rectangle<int> card;
    std::array<juce::Rectangle<int>, 10> genreRects;
    std::array<juce::Rectangle<int>, 2> langRects;
    float t = 0.f, exitT = 0.f;
    bool exiting = false, finished = false;
};
