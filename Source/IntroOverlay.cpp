#include "IntroOverlay.h"

using namespace juce;

IntroOverlay::IntroOverlay (Profile& p, bool firstRun, std::function<void()> onDone)
    : profile (p), first (firstRun), done (std::move (onDone))
{
    setInterceptsMouseClicks (true, true);
    nameEdit.setFont (Font (FontOptions (16.f)));
    nameEdit.setText (profile.name, dontSendNotification);
    nameEdit.setTextToShowWhenEmpty (T (S::IntroNameHint), pal::cream.withAlpha (0.4f));
    nameEdit.setColour (TextEditor::backgroundColourId, pal::cream.withAlpha (0.08f));
    nameEdit.setColour (TextEditor::textColourId, pal::cream);
    nameEdit.setColour (TextEditor::outlineColourId, pal::sand.withAlpha (0.5f));
    nameEdit.setColour (TextEditor::focusedOutlineColourId, pal::ochre);
    nameEdit.setInputRestrictions (24);
    nameEdit.onReturnKey = [this] { enter(); };
    addAndMakeVisible (nameEdit);

    enterBtn.setButtonText (T (first ? S::IntroEnter : S::IntroSave));
    enterBtn.onClick = [this] { enter(); };
    addAndMakeVisible (enterBtn);

    nameEdit.setVisible (! first);
    enterBtn.setVisible (! first);
    if (! first) t = 3.2f;           // al editar el perfil se salta la secuencia de arranque
    startTimerHz (60);
}

void IntroOverlay::resized()
{
    card = getLocalBounds().withSizeKeepingCentre (580, 420).translated (0, 24);
    nameEdit.setBounds (card.getX() + 40, card.getY() + 96, card.getWidth() - 80, 34);
    for (int i = 0; i < 10; ++i)
        genreRects[(size_t) i] = { card.getX() + 40 + (i % 5) * 100, card.getY() + 176 + (i / 5) * 36, 92, 28 };
    langRects[0] = { card.getX() + 40,  card.getY() + 280, 130, 32 };
    langRects[1] = { card.getX() + 180, card.getY() + 280, 130, 32 };
    enterBtn.setBounds (card.getCentreX() - 110, card.getBottom() - 62, 220, 38);
}

void IntroOverlay::enter()
{
    if (exiting) return;
    profile.name = nameEdit.getText().trim();
    if (profile.name.isEmpty()) profile.name = T (S::IntroDefault);
    profile.done = true;
    profile.save();
    exiting = true;
    exitT = 0.f;
    nameEdit.setVisible (false);
    enterBtn.setVisible (false);
}

void IntroOverlay::mouseDown (const MouseEvent& e)
{
    if (exiting || (first && t < 2.9f)) return;
    const auto pt = e.getPosition();
    for (int i = 0; i < 10; ++i) if (genreRects[(size_t) i].contains (pt)) profile.genre = i;
    for (int i = 0; i < 2; ++i)
        if (langRects[(size_t) i].contains (pt))
        {
            profile.lang = i;
            nameEdit.setTextToShowWhenEmpty (T (S::IntroNameHint), pal::cream.withAlpha (0.4f));
            enterBtn.setButtonText (T (first ? S::IntroEnter : S::IntroSave));
        }
}

void IntroOverlay::timerCallback()
{
    t += 1.f / 60.f;
    if (first && t > 2.9f && ! nameEdit.isVisible() && ! exiting)
    {
        nameEdit.setVisible (true);
        enterBtn.setVisible (true);
        nameEdit.grabKeyboardFocus();
    }
    if (exiting)
    {
        exitT += 1.f / 60.f / (first ? 1.9f : 1.0f);
        if (exitT >= 1.f && ! finished)
        {
            finished = true;
            stopTimer();
            auto cb = done;
            MessageManager::callAsync ([cb] { if (cb) cb(); });
        }
    }
    repaint();
}

void IntroOverlay::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre();
    const float W = b.getWidth(), H = b.getHeight();

    // iris de salida: el overlay solo se dibuja FUERA de un circulo que crece
    Graphics::ScopedSaveState ss (g);
    if (exiting)
    {
        const float e = jlimit (0.f, 1.f, (exitT - 0.35f) / 0.65f);
        const float rad = e * e * std::sqrt (W * W + H * H) * 0.62f;
        Path p;
        p.setUsingNonZeroWinding (false);
        p.addRectangle (b);
        p.addEllipse (c.x - rad, c.y - rad, 2.f * rad, 2.f * rad);
        g.reduceClipRegion (p);
    }

    // fondo
    g.setGradientFill (ColourGradient (Colour (0xff120b07), c.x, c.y * 0.8f, Colour (0xff050302), 0.f, 0.f, true));
    g.fillAll();

    // rejilla en perspectiva
    const float horizon = H * 0.62f;
    const float fade = exiting ? 1.f - jlimit (0.f, 1.f, exitT * 1.6f) : 1.f;
    for (int i = -14; i <= 14; ++i)
    {
        g.setColour (pal::sand.withAlpha (0.10f * fade));
        g.drawLine (c.x + (float) i * 14.f, horizon, c.x + (float) i * 150.f, H, 1.f);
    }
    const float ph = std::fmod (t * 0.9f, 1.f);
    for (int i = 0; i < 14; ++i)
    {
        const float k = ((float) i + ph) / 14.f;
        const float y = horizon + std::pow (k, 2.2f) * (H - horizon);
        g.setColour (pal::ochre.withAlpha ((0.05f + 0.35f * k) * fade));
        g.drawLine (0.f, y, W, y, 1.f);
    }

    // anillos giratorios (arcos discontinuos)
    const float ringBoost = exiting ? 1.f + exitT * 2.5f : 1.f;
    const Point<float> rc (c.x, c.y - 36.f);
    for (int r = 0; r < 4; ++r)
    {
        const float rad = (120.f + (float) r * 58.f) * ringBoost;
        const float sp = (r % 2 ? -1.f : 1.f) * (0.35f + 0.2f * (float) r);
        for (int s = 0; s < 6; ++s)
        {
            Path arc;
            const float a0 = t * sp + (float) s * MathConstants<float>::twoPi / 6.f;
            arc.addCentredArc (rc.x, rc.y, rad, rad, 0.f, a0, a0 + 0.55f - 0.05f * (float) r, true);
            g.setColour ((r % 2 ? pal::terracotta : pal::sand).withAlpha ((0.55f - 0.1f * (float) r) * fade));
            g.strokePath (arc, PathStrokeType (r == 0 ? 2.5f : 1.5f));
        }
    }
    // pulso central
    const float pr = 40.f + 6.f * std::sin (t * 3.f);
    g.setGradientFill (ColourGradient (pal::ochre.withAlpha (0.35f * fade), rc.x, rc.y, pal::ochre.withAlpha (0.f), rc.x + pr * 1.8f, rc.y, true));
    g.fillEllipse (rc.x - pr * 1.8f, rc.y - pr * 1.8f, pr * 3.6f, pr * 3.6f);

    // particulas ("motas de datos")
    for (int i = 0; i < 70; ++i)
    {
        const float sx = std::fmod ((float) i * 97.31f, W), sy = std::fmod ((float) i * 53.77f, H);
        const float x = sx + 18.f * std::sin (t * 0.4f + (float) i), y = std::fmod (sy - t * (8.f + (float) (i % 7) * 4.f) + H * 2.f, H);
        g.setColour (pal::cream.withAlpha ((0.15f + 0.25f * std::sin (t * 2.f + (float) i)) * fade * (float) (i % 3 == 0 ? 1 : 0.6)));
        g.fillEllipse (x, y, 2.f, 2.f);
    }

    // linea de escaneo
    const float sy = std::fmod (t * 160.f, H + 80.f) - 40.f;
    g.setGradientFill (ColourGradient (pal::sand.withAlpha (0.f), 0.f, sy - 30.f, pal::sand.withAlpha (0.12f * fade), 0.f, sy, false));
    g.fillRect (0.f, sy - 30.f, W, 30.f);

    // esquinas HUD
    g.setColour (pal::sand.withAlpha (0.6f * fade));
    const float m = 24.f, L = 34.f;
    for (int i = 0; i < 4; ++i)
    {
        const float x = (i & 1) ? W - m : m, y = (i & 2) ? H - m : m, dx = (i & 1) ? -L : L, dy = (i & 2) ? -L : L;
        g.drawLine (x, y, x + dx, y, 2.f);
        g.drawLine (x, y, x, y + dy, 2.f);
    }
    g.setFont (Font (FontOptions (10.f)));
    g.setColour (pal::sand.withAlpha (0.55f * fade));
    const int tick = (int) (t * 9.f);
    for (int i = 0; i < 6; ++i)
        g.drawText (String::toHexString ((tick * 2654435 + i * 7919) & 0xffffff).paddedLeft ('0', 6).toUpperCase()
                        + "  " + String (((tick + i) * 37) % 1000).paddedLeft ('0', 3),
                    (int) m + 6, (int) (m + 44.f + (float) i * 13.f), 120, 12, Justification::centredLeft);

    // titulo con separacion cromatica y glitch ocasional
    const float glitch = std::sin (t * 13.f) > 0.96f ? 6.f : 0.f;
    const float ty = c.y - 168.f;
    g.setFont (Font (FontOptions (64.f)).boldened());
    const Rectangle<float> tr (0.f, ty, W, 76.f);
    g.setColour (pal::terracotta.withAlpha (0.8f * fade));
    g.drawText ("DRUMLAB", tr.translated (-3.f - glitch, 0.f), Justification::centred);
    g.setColour (pal::moss.withAlpha (0.8f * fade));
    g.drawText ("DRUMLAB", tr.translated (3.f + glitch, 0.f), Justification::centred);
    g.setColour (pal::cream.withAlpha (fade));
    g.drawText ("DRUMLAB", tr, Justification::centred);
    g.setFont (Font (FontOptions (13.f)));
    g.setColour (pal::sand.withAlpha (fade));
    g.drawText (T (S::IntroSub), Rectangle<float> (0.f, ty + 74.f, W, 18.f), Justification::centred);

    // secuencia de arranque (se "escribe" sola)
    if (first && t < 3.2f)
    {
        const S lines[4] { S::IntroBoot1, S::IntroBoot2, S::IntroBoot3, S::IntroBoot4 };
        g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 14.f, Font::plain)));
        for (int i = 0; i < 4; ++i)
        {
            const float st = 0.3f + (float) i * 0.65f;
            if (t < st) break;
            const auto s = T (lines[i]);
            const int n = jmin (s.length(), (int) ((t - st) * 70.f));
            g.setColour (pal::cream.withAlpha (0.9f * fade));
            g.drawText (s.substring (0, n) + ((int) (t * 4.f) % 2 && i == 3 ? "_" : ""),
                        Rectangle<float> (c.x - 240.f, c.y - 20.f + (float) i * 22.f, 480.f, 20.f), Justification::centredLeft);
        }
    }

    // tarjeta del formulario
    if (t >= 2.9f && ! exiting)
    {
        const float a = jlimit (0.f, 1.f, (t - 2.9f) / 0.5f);
        const auto cr = card.toFloat().translated (0.f, (1.f - a) * 24.f);
        g.setColour (Colours::black.withAlpha (0.25f * a));
        g.fillRoundedRectangle (cr.translated (0.f, 6.f).expanded (3.f), 24.f);
        g.setGradientFill (ColourGradient (pal::cream.withAlpha (0.16f * a), cr.getX(), cr.getY(), pal::cream.withAlpha (0.05f * a), cr.getX(), cr.getBottom(), false));
        g.fillRoundedRectangle (cr, 22.f);
        g.setColour (pal::sand.withAlpha (0.5f * a));
        g.drawRoundedRectangle (cr, 22.f, 1.4f);

        g.setColour (pal::sand.withAlpha (a));
        g.setFont (Font (FontOptions (11.f)).boldened());
        g.drawText (T (S::IntroName), card.getX() + 40, card.getY() + 74, 300, 16, Justification::centredLeft);
        g.drawText (T (S::IntroGenre), card.getX() + 40, card.getY() + 154, 300, 16, Justification::centredLeft);
        g.drawText (T (S::IntroLang), card.getX() + 40, card.getY() + 258, 300, 16, Justification::centredLeft);

        for (int i = 0; i < 10; ++i)
        {
            const auto r = genreRects[(size_t) i].toFloat();
            const bool sel = (profile.genre == i);
            g.setColour ((sel ? pal::terracotta : pal::cream).withAlpha ((sel ? 0.55f : 0.1f) * a));
            g.fillRoundedRectangle (r, 14.f);
            g.setColour (pal::cream.withAlpha ((sel ? 0.9f : 0.35f) * a));
            g.drawRoundedRectangle (r, 14.f, 1.f);
            g.setFont (Font (FontOptions (10.f)).boldened());
            g.setColour (pal::cream.withAlpha (a));
            g.drawText (dl::genreName (i), r, Justification::centred);
        }
        static const char* langs[2] { "ENGLISH", "ESPAÑOL" };
        for (int i = 0; i < 2; ++i)
        {
            const auto r = langRects[(size_t) i].toFloat();
            const bool sel = (profile.lang == i);
            g.setColour ((sel ? pal::moss : pal::cream).withAlpha ((sel ? 0.65f : 0.1f) * a));
            g.fillRoundedRectangle (r, 16.f);
            g.setColour (pal::cream.withAlpha ((sel ? 0.9f : 0.35f) * a));
            g.drawRoundedRectangle (r, 16.f, 1.f);
            g.setFont (Font (FontOptions (12.f)).boldened());
            g.setColour (pal::cream.withAlpha (a));
            g.drawText (String (CharPointer_UTF8 (langs[i])), r, Justification::centred);
        }
    }

    // destello de bienvenida al salir
    if (exiting && exitT < 0.75f)
    {
        const float a = std::sin (jlimit (0.f, 1.f, exitT / 0.75f) * MathConstants<float>::pi);
        g.setColour (pal::cream.withAlpha (a));
        g.setFont (Font (FontOptions (34.f)).boldened());
        g.drawText (T (S::IntroGranted), Rectangle<float> (0.f, c.y - 50.f, W, 40.f), Justification::centred);
        g.setFont (Font (FontOptions (18.f)));
        g.setColour (pal::sand.withAlpha (a));
        g.drawText (fmt (T (S::IntroWelcome), profile.name.toUpperCase()), Rectangle<float> (0.f, c.y - 6.f, W, 26.f), Justification::centred);
    }
}
