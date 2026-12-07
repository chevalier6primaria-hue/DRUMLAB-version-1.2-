#include "PluginEditor.h"

using namespace juce;
using namespace dl;

//==============================================================================
// Construccion de los controles de las pestanas nuevas
void DrumlabContent::buildTabs()
{
    auto add = [this] (Component& c) { addAndMakeVisible (c); };

    // ---- mezclador: canal 1 = MASTER, canales 2..9 = una parte de la bateria cada uno ----
    auto prep = [&] (Slider& s, Slider::SliderStyle st) { s.setSliderStyle (st); s.setTextBoxStyle (Slider::NoTextBox, false, 0, 0); add (s); };
    prep (masterOut, Slider::LinearVertical);
    masterOutAtt = std::make_unique<SliderAtt> (proc.apvts, masterId (mOut), masterOut);
    for (int p = 0; p < kParts; ++p)
    {
        const size_t k = (size_t) p;
        prep (chVol[k], Slider::LinearVertical);
        chVolAtt[k] = std::make_unique<SliderAtt> (proc.apvts, "vol" + String (p), chVol[k]);
        prep (chPan[k], Slider::LinearHorizontal);
        chPanAtt[k] = std::make_unique<SliderAtt> (proc.apvts, "pan" + String (p), chPan[k]);
    }

    // ---- tabla de ritmos: reproducir, humanizar, borrar ----
    patPlayBtn.onClick = [this] { proc.auditionOpt = proc.auditionOpt.load() == kAuditionMain ? -1 : kAuditionMain; };
    humanAmt.setSliderStyle (Slider::LinearHorizontal);
    humanAmt.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    humanAmt.setRange (0.0, 100.0, 1.0);
    humanAmt.setValue (50.0, dontSendNotification);
    humanizeBtn.onClick = [this] { proc.humanizeMain ((float) humanAmt.getValue() * 0.01f); message = T (S::MsgHumanized); usedOpt = -1; };
    patClearBtn.onClick = [this] { proc.setPattern (0, Pattern()); usedOpt = -1; };
    for (auto* b : { &patPlayBtn, &humanizeBtn, &patClearBtn }) add (*b);
    add (humanAmt);

    // ---- remates ----
    for (int i = 0; i < 4; ++i)
    {
        fillLenBtn[(size_t) i].onClick = [this, i]
        {
            fillLenSel = i;
            for (int j = 0; j < 4; ++j) fillLenBtn[(size_t) j].setToggleState (j == i, dontSendNotification);
        };
        add (fillLenBtn[(size_t) i]);
    }
    fillLenBtn[0].setToggleState (true, dontSendNotification);
    fillGenBtn.onClick = [this] { generateFillOptions(); };
    fillApplyBtn.onClick = [this] { applyFillToPattern(); };
    fillClearBtn.onClick = [this] { proc.clearCurrentFill(); usedFill = -1; };
    fillMidiBtn.onClick = [this] { saveMidiDialog(); };
    auto wavWithFill = [this]
    {
        const auto docs = File::getSpecialLocation (File::userDocumentsDirectory);
        chooser = std::make_unique<FileChooser> (T (S::SaveFull), docs.getChildFile (baseName() + "_fill.wav"), "*.wav");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                              [this] (const FileChooser& fc) { const auto f = fc.getResult(); if (f != File()) startExportTo (f.withFileExtension ("wav"), false, false, true); });
    };
    fillWavBtn.onClick = wavWithFill;
    for (auto* b : { &fillGenBtn, &fillApplyBtn, &fillClearBtn, &fillWavBtn, &fillMidiBtn }) add (*b);
    for (int i = 0; i < 3; ++i)
    {
        const size_t k = (size_t) i;
        fPlay[k].onClick = [this, i] { if (fillOpts[(size_t) i].valid) proc.auditionOpt = proc.auditionOpt.load() == 3 + i ? -1 : 3 + i; };
        fUse[k].onClick = [this, i] { useFill (i); };
        fNope[k].onClick = [this, i] { rejectFill (i); };
        for (auto* b : { &fPlay[k], &fUse[k], &fNope[k] }) { b->setEnabled (false); add (*b); }
    }

    // ---- TABBIE ----
    tbLoadBtn.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> (T (S::ChooseSong), File(), "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                              [this] (const FileChooser& fc) { const auto f = fc.getResult(); if (f.existsAsFile()) tabbieLoad (f); });
    };
    tbRecreateBtn.onClick = [this] { tabbieDo (0); };
    tbInspireBtn.onClick = [this] { tabbieDo (1); };
    tbMyKitBtn.onClick = [this] { tbAiSound = false; updateTabbieControls(); };
    tbAiKitBtn.onClick = [this] { tbAiSound = true; updateTabbieControls(); };
    tbPlayBtn.onClick = [this] { proc.auditionOpt = proc.auditionOpt.load() == kAuditionMain ? -1 : kAuditionMain; };
    tbWavBtn.onClick = wavWithFill;
    tbMidiBtn.onClick = [this] { saveMidiDialog(); };
    tbNewBtn.onClick = [this] { proc.tabbieReset(); tbView = 0; tbNote = {}; tbMode = -1; updateTabbieControls(); };
    tbLink.setURL (URL ("https://sites.google.com/view/tapelab-free-vst3-audio-plugin/full-page-embed"));
    tbLink.setFont (Font (FontOptions (13.f)).boldened(), false, Justification::centred);
    tbLink.setColour (HyperlinkButton::textColourId, pal::ochre);
    for (auto* b : { &tbLoadBtn, &tbRecreateBtn, &tbInspireBtn, &tbMyKitBtn, &tbAiKitBtn, &tbPlayBtn, &tbWavBtn, &tbMidiBtn, &tbNewBtn }) add (*b);
    add (tbLink);

    // ---- menu flotante de la IA de ritmos (se mueve por toda la ventana, menos en TABBIE) ----
    aiPanelComp.painter = [this] (Graphics& g) { drawAI (g); };
    for (Component* c : { (Component*) &genreBox, (Component*) &genBtn, (Component*) &creativity })
        aiPanelComp.addAndMakeVisible (*c);
    for (size_t i = 0; i < 3; ++i)
    {
        aiPanelComp.addAndMakeVisible (playBtn[i]);
        aiPanelComp.addAndMakeVisible (useBtn[i]);
        aiPanelComp.addAndMakeVisible (nopeBtn[i]);
    }
    addChildComponent (aiPanelComp);
    aiFloat.onClick = [this] { toggleAiPanel(); };
    aiFloat.onMoved = [this] { layoutAiPanel(); };
    addAndMakeVisible (aiFloat);
}

void DrumlabContent::layoutAiPanel()
{
    if (aiFloat.getWidth() == 0) return;
    const auto fb = aiFloat.getBounds();
    int x = fb.getRight() - aiPanelComp.getWidth();
    int y = fb.getY() - aiPanelComp.getHeight() - 8;
    if (y < 0) y = fb.getBottom() + 8;
    x = jlimit (0, jmax (0, getWidth() - aiPanelComp.getWidth()), x);
    y = jlimit (0, jmax (0, getHeight() - aiPanelComp.getHeight()), y);
    aiPanelComp.setTopLeftPosition (x, y);
}

void DrumlabContent::toggleAiPanel()
{
    aiOpen = ! aiOpen;
    aiPanelComp.setVisible (aiOpen && tab != tabTabbie);
    layoutAiPanel();
    if (aiOpen) { aiPanelComp.toFront (false); aiFloat.toFront (false); }
}

//==============================================================================
// Mezclador: canal 1 = MASTER y un canal por parte
void DrumlabContent::drawMixer (Graphics& g)
{
    drawGlass (g, mixerArea.toFloat(), 22.f);
    g.setColour (pal::sand);
    g.setFont (Font (FontOptions (10.f)).boldened());
    g.drawText (T (S::MixTitle), mixerArea.getX() + 16, mixerArea.getY() + 7, 470, 12, Justification::centredLeft);

    for (int c = 0; c < 9; ++c)
    {
        const int p = c - 1;
        const int sx = mixerArea.getX() + 10 + c * 54;
        const bool master = (c == 0);
        const auto& fader = master ? masterOut : chVol[(size_t) p];
        const bool has = master || proc.bank.has (p);

        if (c > 0)
        {
            g.setColour (pal::cream.withAlpha (0.12f));
            g.drawLine ((float) sx, (float) mixerArea.getY() + 26.f, (float) sx, (float) mixerArea.getBottom() - 12.f, 1.f);
        }
        g.setColour (master ? pal::ochre : pal::cream.withAlpha (has ? 0.95f : 0.4f));
        g.setFont (Font (FontOptions (10.f)).boldened());
        g.drawText (master ? String (T (S::MixMaster)) : String (partShort (p)), sx, mixerArea.getY() + 24, 54, 12, Justification::centred);
        g.setColour (pal::sand.withAlpha (0.6f));
        g.setFont (9.f);
        g.drawText (String (c + 1), sx, mixerArea.getY() + 38, 54, 10, Justification::centred);

        const auto fb = fader.getBounds();
        const float level = master ? jlimit (0.f, 1.f, proc.outLevel.load()) : jlimit (0.f, 1.f, hitA[(size_t) p]);
        g.setColour (pal::cream.withAlpha (0.1f));
        g.fillRect ((float) sx + 45.f, (float) fb.getY(), 5.f, (float) fb.getHeight());
        g.setColour (level > 0.85f ? pal::terracotta : pal::moss.brighter (0.6f));
        g.fillRect ((float) sx + 45.f, (float) fb.getBottom() - (float) fb.getHeight() * level, 5.f, (float) fb.getHeight() * level);

        g.setColour (pal::cream.withAlpha (has ? 0.8f : 0.4f));
        g.setFont (Font (FontOptions (9.f)).boldened());
        g.drawText (String (fader.getValue(), 1) + " dB", sx, fb.getBottom() + 2, 54, 11, Justification::centred);
        if (! master)
        {
            const double pv = chPan[(size_t) p].getValue();
            g.setColour (pal::cream.withAlpha (0.6f));
            g.drawText (std::abs (pv) < 0.02 ? String ("C") : (pv < 0 ? "L" : "R") + String ((int) std::round (std::abs (pv) * 100.0)),
                        sx, chPan[(size_t) p].getBottom() + 1, 54, 11, Justification::centred);
        }
        else
        {
            g.setColour (pal::cream.withAlpha (0.6f));
            g.drawText ("OUT", sx, mixerArea.getBottom() - 30, 54, 11, Justification::centred);
        }
    }
}

//==============================================================================
// Remates
void DrumlabContent::generateFillOptions()
{
    bool present[kParts];
    bool any = false;
    for (int p = 0; p < kParts; ++p) { present[p] = proc.bank.has (p); any = any || present[p]; }
    const auto base = proc.getPattern (0);
    bool hits = false;
    for (int p = 0; p < kParts; ++p) for (int s = 0; s < kSteps; ++s) hits = hits || base.vel[p][s] > 0;
    if (! any || ! hits) { message = T (S::MsgFillNeed); return; }

    static const int lens[4] { 0, 4, 8, 16 };
    ++fillSeed;
    generateFills (base, genreIndex(), proc.getBpm(), present, proc.fillTaste, lens[fillLenSel],
                   fillSeed * 7919u + (juce::uint32) Time::getMillisecondCounter(), fillOpts.data());
    for (int i = 0; i < 3; ++i) proc.setPattern (4 + i, fillOpts[(size_t) i].pat);
    usedFill = -1;
    proc.auditionOpt = fillOpts[0].valid ? 3 : -1;           // suena la primera enseguida
    message = T (S::MsgFillsReady);
}

void DrumlabContent::useFill (int i)
{
    const auto& o = fillOpts[(size_t) i];
    if (! o.valid) return;
    learnFill (proc.fillTaste, genreIndex(), o.traits, true);     // aprende: este tipo de remate te gusta
    proc.saveFillTaste();
    proc.setCurrentFill (o.pat, o.start);
    usedFill = i;
    message = fmt (T (S::MsgFillUsed), String (o.name));
}

void DrumlabContent::rejectFill (int i)
{
    const auto& o = fillOpts[(size_t) i];
    if (! o.valid) return;
    learnFill (proc.fillTaste, genreIndex(), o.traits, false);    // aprende: evita remates como este
    proc.saveFillTaste();
    if (usedFill == i) usedFill = -1;

    bool present[kParts];
    for (int p = 0; p < kParts; ++p) present[p] = proc.bank.has (p);
    static const int lens[4] { 0, 4, 8, 16 };
    FillOption fresh[3];
    ++fillSeed;
    generateFills (proc.getPattern (0), genreIndex(), proc.getBpm(), present, proc.fillTaste, lens[fillLenSel],
                   fillSeed * 104729u + (juce::uint32) Time::getMillisecondCounter(), fresh);
    fillOpts[(size_t) i] = fresh[i];                              // en su lugar sale otra opcion, ya con tu gusto actualizado
    proc.setPattern (4 + i, fillOpts[(size_t) i].pat);
    message = T (S::MsgFillNope);
}

void DrumlabContent::applyFillToPattern()
{
    Pattern f;
    int st = 24;
    if (! proc.getCurrentFill (f, st)) return;
    proc.setPattern (0, applyFillTail (proc.getPattern (0), f, st));
    message = T (S::MsgFillApplied);
}

void DrumlabContent::drawFills (Graphics& g)
{
    drawGlass (g, kitArea.toFloat(), 22.f);
    const bool es = profile.lang == 1;

    g.setColour (pal::cream.withAlpha (0.8f));
    g.setFont (Font (FontOptions (12.f)));
    g.drawText (fmt (T (S::FillInfo), String ((int) std::round (proc.getBpm())), genreName (genreIndex()), String (proc.fillTaste.votes)),
                662, 112, kitArea.getRight() - 680, 28, Justification::centredLeft);

    static const char* namesEn[3] { "A   SIMPLE", "B   MEDIUM", "C   BUSY" };
    static const char* namesEs[3] { "A   SIMPLE", "B   MEDIO", "C   CARGADO" };
    static const char* trEn[FillTraits::kN] { "DENSITY", "TOMS", "BUILD-UP", "OFFBEAT", "ROLL", "CRASH" };
    static const char* trEs[FillTraits::kN] { "DENSIDAD", "TOMS", "SUBIDA", "CONTRATIEMPO", "REDOBLE", "PLATILLO" };
    const auto rows = gridRows();
    const float step = proc.playStep.load();
    const int aud = proc.auditionOpt.load();

    for (int i = 0; i < 3; ++i)
    {
        const auto c = fCards[(size_t) i].toFloat();
        const bool used = usedFill == i;
        g.setColour (pal::cream.withAlpha (used ? 0.16f : 0.06f));
        g.fillRoundedRectangle (c, 16.f);
        g.setColour (used ? pal::terracotta : pal::cream.withAlpha (0.3f));
        g.drawRoundedRectangle (c, 16.f, used ? 2.f : 1.f);
        g.setColour (pal::cream);
        g.setFont (Font (FontOptions (13.f)).boldened());
        g.drawText (es ? namesEs[i] : namesEn[i], c.getX() + 14.f, c.getY() + 8.f, c.getWidth() - 28.f, 18.f, Justification::centredLeft);

        const auto& o = fillOpts[(size_t) i];
        if (! o.valid)
        {
            g.setColour (pal::cream.withAlpha (0.4f));
            g.setFont (12.f);
            g.drawText (T (S::BtnFillGen), c.withTrimmedBottom (44), Justification::centred);
            continue;
        }

        const float x0 = c.getX() + 14.f, cw = (c.getWidth() - 28.f) / (float) kSteps;
        const float rh = jmin (12.f, 104.f / (float) jmax (1, (int) rows.size()));
        const float gy = c.getY() + 34.f;
        g.setColour (pal::terracotta.withAlpha (0.16f));                       // la zona del remate
        g.fillRoundedRectangle (x0 + (float) o.start * cw - 1.f, gy - 3.f, (float) (kSteps - o.start) * cw + 2.f, rh * (float) rows.size() + 6.f, 4.f);
        for (size_t r = 0; r < rows.size(); ++r)
            for (int s = 0; s < kSteps; ++s)
            {
                const int v = o.pat.vel[rows[r]][s];
                g.setColour (v ? pal::sand.withAlpha (0.35f + 0.65f * (float) v / 127.f) : pal::cream.withAlpha (0.07f));
                g.fillRect (x0 + (float) s * cw, gy + (float) r * rh, cw - 1.f, rh - 1.5f);
            }
        if (aud == 3 + i && step >= 0.f)
        {
            g.setColour (pal::cream.withAlpha (0.5f));
            g.fillRect (x0 + std::floor (step) * cw, gy - 2.f, cw - 1.f, rh * (float) rows.size() + 4.f);
        }

        // rasgos medidos del remate (lo que la IA aprende de tus decisiones)
        for (int t = 0; t < FillTraits::kN; ++t)
        {
            const float bx = c.getX() + 14.f + (float) (t % 2) * 154.f, by = c.getY() + 156.f + (float) (t / 2) * 24.f;
            g.setColour (pal::cream.withAlpha (0.7f));
            g.setFont (Font (FontOptions (9.f)).boldened());
            g.drawText (es ? trEs[t] : trEn[t], bx, by, 70.f, 12.f, Justification::centredLeft);
            g.setColour (pal::cream.withAlpha (0.12f));
            g.fillRoundedRectangle (bx, by + 13.f, 140.f, 5.f, 2.5f);
            g.setColour (pal::ochre);
            g.fillRoundedRectangle (bx, by + 13.f, 140.f * jlimit (0.02f, 1.f, o.traits.v[t]), 5.f, 2.5f);
        }
    }

    Pattern f;
    int st = 24;
    g.setColour (pal::sand);
    g.setFont (Font (FontOptions (12.f)).boldened());
    g.drawText (proc.getCurrentFill (f, st) ? fmt (T (S::FillChosen), usedFill >= 0 ? String (fillOpts[(size_t) usedFill].name) : String ("*"), String (st))
                                            : T (S::FillNone), 44, 510, kitArea.getWidth() - 60, 16, Justification::centredLeft);

    g.setColour (pal::cream.withAlpha (0.6f));
    g.setFont (Font (FontOptions (11.f)));
    g.drawFittedText (T (S::FillHonest), Rectangle<int> (44, 540, kitArea.getWidth() - 60, 40), Justification::topLeft, 3);
    g.setColour (pal::sand);
    g.setFont (Font (FontOptions (11.f)).boldened());
    g.drawText (T (S::FillTitle), kitArea.getX() + 20, kitArea.getBottom() - 26, kitArea.getWidth() - 40, 14, Justification::centredLeft);
}

//==============================================================================
// TABBIE
void DrumlabContent::tabbieLoad (const File& f)
{
    proc.tabbieStart (f);
    tbView = 1;
    tbStartMs = Time::getMillisecondCounter();
    tbNote = {};
    tbMode = -1;
    updateTabbieControls();
}

void DrumlabContent::tabbieDo (int mode)
{
    const auto weak = proc.tabbieApply (mode, tbAiSound, genreIndex());
    tbMode = mode;
    tbNote = fmt (T (S::MsgTbApplied), T (mode == 0 ? S::BtnTbRecreate : S::BtnTbInspire));
    message = tbNote;
    if (weak.isNotEmpty()) tbNote += "\n" + T (S::TbWeak);
    usedOpt = -1;
    proc.auditionOpt = kAuditionMain;                        // suena enseguida
}

void DrumlabContent::saveMidiDialog()
{
    const auto docs = File::getSpecialLocation (File::userDocumentsDirectory);
    chooser = std::make_unique<FileChooser> (T (S::SaveMidi), docs.getChildFile (baseName() + ".mid"), "*.mid");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [this] (const FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f == File()) return;
                              const auto t = f.withFileExtension ("mid");
                              message = proc.exportMidi (t, true) ? fmt (T (S::MsgMidiSaved), t.getFileName()) : T (S::MsgMidiFail);
                          });
}

void DrumlabContent::updateTabbieControls()
{
    const bool tb = tab == tabTabbie;
    tbLoadBtn.setVisible (tb && (tbView == 0 || tbView == 3));
    const bool res = tb && tbView == 2;
    for (auto* b : { &tbRecreateBtn, &tbInspireBtn, &tbMyKitBtn, &tbAiKitBtn, &tbPlayBtn, &tbWavBtn, &tbMidiBtn, &tbNewBtn }) b->setVisible (res);
    tbLink.setVisible (tb && tbView == 1);
    tbMyKitBtn.setToggleState (! tbAiSound, dontSendNotification);
    tbAiKitBtn.setToggleState (tbAiSound, dontSendNotification);
    tbRecreateBtn.setToggleState (tbMode == 0, dontSendNotification);
    tbInspireBtn.setToggleState (tbMode == 1, dontSendNotification);
}

void DrumlabContent::drawTabbie (Graphics& g)
{
    drawGlass (g, kitArea.toFloat(), 22.f);
    const int W = getWidth();
    g.setColour (pal::sand);
    g.setFont (Font (FontOptions (11.f)).boldened());
    g.drawText (T (S::TbTitle), kitArea.getX() + 20, kitArea.getBottom() - 26, kitArea.getWidth() - 40, 14, Justification::centredLeft);

    if (tbView == 0 || tbView == 3)                                  // esperando una cancion
    {
        const auto zone = Rectangle<float> ((float) W * 0.5f - 300.f, 170.f, 600.f, 270.f);
        g.setColour (pal::cream.withAlpha (0.06f));
        g.fillRoundedRectangle (zone, 24.f);
        Path dash;
        dash.addRoundedRectangle (zone, 24.f);
        PathStrokeType st (1.5f);
        const float dl[2] { 8.f, 6.f };
        Path stroked;
        st.createDashedStroke (stroked, dash, dl, 2);
        g.setColour (pal::cream.withAlpha (0.45f));
        g.fillPath (stroked);
        g.setColour (pal::cream.withAlpha (0.9f));
        g.setFont (Font (FontOptions (17.f)).boldened());
        g.drawText (T (S::TbDrop), zone.withHeight (110.f).translated (0.f, 40.f), Justification::centred);
        if (tbView == 3)
        {
            g.setColour (pal::terracotta);
            g.setFont (13.f);
            g.drawText (fmt (T (S::TbError), proc.tabbieErrorText()), zone.withTrimmedTop (200.f), Justification::centred);
        }
        return;
    }

    if (tbView == 1)                                                 // razonando
    {
        const float cx = (float) W * 0.5f, cy = 250.f;
        const int st = proc.tabbieState();
        const float prog = st == 1 ? proc.tabbieProgress() : 1.f;
        for (int k = 0; k < 3; ++k)
        {
            const float ph = std::fmod (timeSec * 0.8f + (float) k * 0.33f, 1.f);
            g.setColour (pal::ochre.withAlpha ((1.f - ph) * 0.6f));
            g.drawEllipse (cx - 30.f - ph * 60.f, cy - 30.f - ph * 60.f, 60.f + ph * 120.f, 60.f + ph * 120.f, 2.f);
        }
        g.setColour (pal::terracotta);
        g.fillEllipse (cx - 22.f, cy - 22.f, 44.f, 44.f);
        g.setColour (pal::cream);
        g.setFont (Font (FontOptions (20.f)).boldened());
        g.drawText ("T", Rectangle<float> (cx - 22.f, cy - 22.f, 44.f, 44.f), Justification::centred);

        const bool done = st != 1;
        g.setColour (pal::cream);
        g.setFont (Font (FontOptions (22.f)).boldened());
        g.drawText (done ? T (S::TbDone) : (prog < 0.85f ? T (S::TbThinking) : T (S::TbAlmost)), (int) cx - 300, 336, 600, 30, Justification::centred);
        static const S stages[5] { S::TbStage0, S::TbStage1, S::TbStage2, S::TbStage3, S::TbStage4 };
        g.setColour (pal::sand);
        g.setFont (13.f);
        g.drawText (done ? proc.tabbieSongName() : T (stages[jlimit (0, 4, proc.tabbieStage())]) + "...", (int) cx - 300, 368, 600, 18, Justification::centred);
        g.setColour (pal::cream.withAlpha (0.15f));
        g.fillRoundedRectangle (cx - 210.f, 398.f, 420.f, 6.f, 3.f);
        g.setColour (pal::ochre);
        g.fillRoundedRectangle (cx - 210.f, 398.f, 420.f * jlimit (0.02f, 1.f, prog), 6.f, 3.f);
        g.setColour (pal::cream.withAlpha (0.75f));
        g.setFont (12.f);
        g.drawText (T (S::TbWeb), (int) cx - 330, 416, 660, 18, Justification::centred);
        return;
    }

    // ---- resultado ----
    auto rp = proc.tabbieResult();
    if (rp == nullptr) return;
    const auto& r = *rp;
    const bool es = profile.lang == 1;

    g.setColour (pal::cream);
    g.setFont (Font (FontOptions (16.f)).boldened());
    g.drawText (proc.tabbieSongName(), 44, 108, 700, 22, Justification::centredLeft);
    g.setColour (pal::cream.withAlpha (0.8f));
    g.setFont (12.f);
    g.drawText (fmt (T (S::TbStats), String (r.bpm, 1), String (r.eventsTotal), String (r.fillsDetected)), 44, 130, 700, 16, Justification::centredLeft);

    {   // evidencia de bateria real
        const float ev = r.drumEvidence;
        const auto col = ev >= 0.6f ? pal::moss.brighter (0.7f) : (ev >= 0.35f ? pal::ochre : pal::terracotta);
        g.setColour (col);
        g.setFont (Font (FontOptions (12.f)).boldened());
        g.drawText (T (ev >= 0.6f ? S::TbEvClear : (ev >= 0.35f ? S::TbEvMaybe : S::TbEvNone)) + "  " + String ((int) std::round (ev * 100.f)) + "%",
                    W - 24 - 20 - 300, 112, 300, 16, Justification::centredRight);
        g.setColour (pal::cream.withAlpha (0.15f));
        g.fillRoundedRectangle ((float) W - 24.f - 20.f - 300.f, 134.f, 300.f, 6.f, 3.f);
        g.setColour (col);
        g.fillRoundedRectangle ((float) W - 24.f - 20.f - 300.f, 134.f, 300.f * jlimit (0.02f, 1.f, ev), 6.f, 3.f);
    }

    // patron reconstruido
    {
        const float x0 = 100.f, cw = 440.f / (float) kSteps;
        int row = 0;
        for (int p = 0; p < kParts; ++p)
        {
            bool any = false;
            for (int s = 0; s < kSteps; ++s) any = any || r.groove.vel[p][s] > 0;
            if (! any) continue;
            const float y = 162.f + (float) row * 18.f;
            g.setColour (pal::cream.withAlpha (0.85f));
            g.setFont (Font (FontOptions (10.f)).boldened());
            g.drawText (partShort (p), 44, (int) y, 52, 16, Justification::centredLeft);
            for (int s = 0; s < kSteps; ++s)
            {
                const int v = r.groove.vel[p][s];
                g.setColour (v ? Colour (pal::terracotta).interpolatedWith (pal::ochre, (float) v / 127.f) : pal::cream.withAlpha ((s % 4 == 0) ? 0.1f : 0.05f));
                g.fillRoundedRectangle (x0 + (float) s * cw, y, cw - 1.5f, 15.f, 2.f);
            }
            if (++row >= 8) break;
        }
    }

    // lo que se entendio de cada parte
    {
        g.setColour (pal::sand);
        g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 10.f, Font::bold)));
        g.drawText (T (S::TbCols), 580, 148, 500, 14, Justification::centredLeft);
        static const char* nm[kParts] { "KICK", "SNARE", "CLAP", "HAT", "OPEN", "TOM", "CYMB", "PERC" };
        int row = 0;
        g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 10.5f, Font::plain)));
        for (int p = 0; p < kParts; ++p)
        {
            const auto& t = r.part[p];
            if (t.hits < 3.f) continue;
            g.setColour (pal::cream.withAlpha (0.9f));
            g.drawText (String::formatted ("%-6s %5.0f  %5.1fms %6.0fms  %+3.0f/%+3.0f/%+3.0f   %3.0f%%", nm[p], (double) t.hits, (double) t.attackMs,
                                           (double) t.decayMs, (double) t.lowDb, (double) t.midDb, (double) t.highDb, (double) (t.comp * 100.f)),
                        580, 166 + row * 18, 510, 16, Justification::centredLeft);
            ++row;
        }
        g.setColour (pal::cream.withAlpha (0.7f));
        g.setFont (11.f);
        g.drawText (String (es ? "Reverb " : "Reverb ") + String ((int) std::round (r.reverb * 100.f)) + "%   Delay " + String ((int) std::round (r.delay * 100.f))
                        + "%   " + (es ? "Compresión del bus " : "Bus compression ") + String ((int) std::round (r.busComp * 100.f)) + "%   "
                        + (es ? "Ancho " : "Width ") + String ((int) std::round (r.width * 100.f)) + "%",
                    580, 166 + row * 18 + 4, 510, 16, Justification::centredLeft);
    }

    if (r.drumEvidence < 0.35f)
    {
        g.setColour (pal::terracotta.withAlpha (0.9f));
        g.setFont (Font (FontOptions (12.f)).boldened());
        g.drawFittedText (T (S::TbWeak), Rectangle<int> (44, 340, W - 120, 44), Justification::topLeft, 3);
    }

    g.setColour (pal::cream.withAlpha (0.65f));
    g.setFont (11.f);
    g.drawText (T (S::TbRecreateHint), 44, 472, 330, 14, Justification::centredLeft);
    g.drawText (T (S::TbInspireHint), 384, 472, 330, 14, Justification::centredLeft);
    g.drawFittedText (T (S::TbSoundHint), Rectangle<int> (304, 504, W - 340, 32), Justification::centredLeft, 2);
    if (tbNote.isNotEmpty())
    {
        g.setColour (pal::sand);
        g.setFont (Font (FontOptions (12.f)).boldened());
        g.drawFittedText (tbNote, Rectangle<int> (44, 604, W - 120, 40), Justification::topLeft, 3);
    }
}
