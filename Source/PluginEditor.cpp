#include "PluginEditor.h"

using ui::fr; using ui::num;

MasseView::MasseView (MasseProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);

    setupKnob (driveKnob, "drive", "drive",
               fr ("Drive : pousse le son dans l'écrêtage. À 0 dB, un son qui reste sous 0 dBFS n'est pas écrêté. Monte jusqu'à ce que le kick commence à saturer, puis règle Détail."));
    setupKnob (shapeKnob, "shape", fr ("doux \xe2\x86\x92 dur"),
               fr ("Forme de l'écrêtage. À gauche (0) : doux, plus rond et plus chaud, un peu moins fort. À droite (100) : dur, le plus de volume et d'impact."));
    setupKnob (detailKnob, "detail", fr ("détail"),
               fr ("Détail : la place gardée sous le plafond pour ce qui est posé sur le kick et la basse (hats, voix, synthés). "
                   "À 0 : écrêteur classique. À 100 : le kick et la basse cèdent, le reste est presque entier, avec moins de volume et de grave. Sur une batterie seule, reste vers 0 à 25."));
    setupKnob (goldKnob, "gold", "or",
               fr ("Or : remonte les passages faibles, jusqu'à 6 dB, sans toucher aux crêtes. Remplit le creux entre les kicks. "
                   "Commence vers 2 ou 3 dB : trop haut, le kick se détache moins."));
    setupKnob (ceilKnob, "ceiling", "plafond", fr ("Plafond : niveau maximal de sortie."));

    // header
    presetBox.addItemList (MasseProcessor::presetNames(), 1);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.setTooltip (fr ("Presets d'usine : points de départ. Tips et Bypass sont conservés."));
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0) proc.applyPreset (id - 1);
        presetBox.setSelectedId (0, juce::dontSendNotification);
    };
    addAndMakeVisible (presetBox);

    for (int s = 0; s < 2; ++s)
    {
        abBtn[s].setButtonText (s == 0 ? "a" : "b");
        abBtn[s].setTooltip (fr ("Comparateur A/B : deux mémoires de réglages. Le réglage en cours est mémorisé quand tu bascules."));
        abBtn[s].onClick = [this, s] { proc.selectAB (s); };
        addAndMakeVisible (abBtn[s]);
    }
    copyBtn.setButtonText (fr ("a \xe2\x86\x92 b"));
    copyBtn.setTooltip (fr ("Copie le réglage en cours dans l'autre mémoire."));
    copyBtn.onClick = [this] { proc.copyToOtherSlot(); };
    addAndMakeVisible (copyBtn);

    bypassBtn.setClickingTogglesState (true);
    bypassBtn.setColour (juce::TextButton::buttonOnColourId, ui::deep);
    bypassBtn.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    bypassBtn.setTooltip (fr ("Bypass : signal d'origine, latence compensée et sans clic."));
    addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<ButtonAtt> (proc.apvts, "bypass", bypassBtn);

    tipsBtn.setButtonText ("tips");
    tipsBtn.setTooltip (fr ("Affiche les info-bulles."));
    addAndMakeVisible (tipsBtn);
    tipsAtt = std::make_unique<ButtonAtt> (proc.apvts, "tips", tipsBtn);

    auto toggle = [this] (juce::ToggleButton& b, std::unique_ptr<ButtonAtt>& att, const char* id, const char* text, const char* tip)
    {
        b.setButtonText (fr (text));
        b.setTooltip (fr (tip));
        addAndMakeVisible (b);
        att = std::make_unique<ButtonAtt> (proc.apvts, id, b);
    };
    toggle (linkBtn, linkAtt, "link", "lié à la sortie",
            "Drive lié : la sortie baisse d'autant que le Drive monte. Tu règles la saturation sans que le volume grimpe. "
            "Le gain est fixe, donc utilisable à l'export. Attention : le plafond baisse aussi d'autant.");
    toggle (strictBtn, strictAtt, "strict", "strict",
            "Plafond strict : aucun échantillon ne dépasse le plafond. Coupé, le son est un peu plus propre, mais de rares crêtes dépassent : "
            "à réserver au cas où un limiteur suit.");
    toggle (matchBtn, matchAtt, "match", "volume égal",
            "Pour l'écoute seulement : ramène la sortie au volume de l'entrée, pour juger le son et non le niveau. À couper avant d'exporter.");
    toggle (deltaBtn, deltaAtt, "delta", "delta", "N'écoute que ce que Masse retire.");

    setOpaque (true);
    setSize (baseW, baseH);
    startTimerHz (30);
}

MasseView::~MasseView()
{
    stopTimer();
    tooltipWindow.reset();
    setLookAndFeel (nullptr);
}

void MasseView::setupKnob (Knob& k, const juce::String& paramId, const juce::String& title, const juce::String& tip)
{
    k.paramId = paramId; k.title = title;
    k.slider.setRotaryParameters (juce::MathConstants<float>::pi * -0.75f, juce::MathConstants<float>::pi * 0.75f, true);
    k.slider.setTooltip (tip);
    k.slider.setMouseDragSensitivity (220);
    k.slider.setVelocityBasedMode (false);
    addAndMakeVisible (k.slider);
    k.att = std::make_unique<SliderAtt> (proc.apvts, paramId, k.slider);
    if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (paramId)))
        k.slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    k.slider.onValueChange = [this] { repaint(); };
}

void MasseView::setParam (const juce::String& id, float value)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

float MasseView::param (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }

juce::String MasseView::paramText (const juce::String& id) const
{
    if (auto* prm = proc.apvts.getParameter (id)) return prm->getCurrentValueAsText();
    return {};
}

void MasseView::resized()
{
    ui::placeTopBar (baseW, { &abBtn[0], &abBtn[1], &copyBtn }, &presetBox, { &bypassBtn, &tipsBtn });

    ui::placeKnob (driveKnob.slider, 128, 262, 60);
    ui::placeKnob (shapeKnob.slider, 268, 150, 27);
    ui::placeKnob (detailKnob.slider, 356, 150, 27);
    ui::placeKnob (goldKnob.slider, 268, 300, 27);
    ui::placeKnob (ceilKnob.slider, 356, 300, 27);

    linkTrack = ui::placeSegment ({ &linkBtn }, 24, 422);
    ceilTrack = ui::placeSegment ({ &strictBtn }, 24 + ui::segmentWidth ({ &linkBtn }) + 24, 422);
    const int mw = ui::segmentWidth ({ &matchBtn }), dw = ui::segmentWidth ({ &deltaBtn }), x = baseW - 24 - mw - 6 - dw;
    listenTrack = ui::placeSegment ({ &matchBtn }, x, 422);
    ui::placeSegment ({ &deltaBtn }, x + mw + 6, 422);

    outMaxRect = { display.getCentreX(), 310, display.getWidth() / 2, 62 };
    for (int k = 0; k < ms::Engine::numStages; ++k)
        maxRect[k] = { display.getX() + 56, 92 + k * 104, display.getWidth() - 112, 72 };
}

void MasseView::timerCallback()
{
    abBtn[0].setToggleState (proc.currentAB == 0, juce::dontSendNotification);
    abBtn[1].setToggleState (proc.currentAB == 1, juce::dontSendNotification);

    const bool tips = param ("tips") > 0.5f;
    if (tips && tooltipWindow == nullptr) tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 600);
    else if (! tips && tooltipWindow != nullptr) tooltipWindow.reset();

    auto follow = [] (float& v, float target) { v = target > v ? target : v + 0.35f * (target - v); };
    follow (meterIn, proc.engine.meterInDb.load());
    follow (meterOut, proc.engine.meterOutDb.load());
    for (int k = 0; k < ms::Engine::numStages; ++k) stageNow[k].push (proc.engine.nowDb[k].load());
    if (const float o = proc.engine.outNowDb.load(); o >= outNow) { outNow = o; outWait = 12; } else if (outWait > 0) --outWait; else outNow = std::max (o, outNow - 1.0f);
    repaint (display);
}

void MasseView::mouseDown (const juce::MouseEvent& e)
{
    // click on a MAX value: reset the held maxima
    for (auto& r : maxRect)
        if (r.contains (e.getPosition())) { proc.engine.resetMax = true; return; }
    if (outMaxRect.contains (e.getPosition())) proc.engine.resetMax = true;
}

// ---------------------------------------------------------------- painting
void MasseView::drawAnalysis (juce::Graphics& g)
{
    using namespace juce;
    const auto centred = Justification::centred;
    auto& e = proc.engine;
    ui::drawPanel (g, display);

    // ---- levels, on both sides
    auto level = [&] (float cx, float db, const char* label)
    {
        ui::text (g, label, { cx - 20, 78, 40, 18 }, 13.0f, 1, centred);
        const Rectangle<float> bar (cx - 4, 102, 8, 172);
        g.setColour (ui::ink.withAlpha (0.13f));
        g.fillRoundedRectangle (bar, 4.0f);
        const float h = bar.getHeight() * jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
        g.setColour (ui::deep);
        if (h > 1.0f) g.fillRoundedRectangle (bar.withTop (bar.getBottom() - jmax (8.0f, h)), 4.0f);
        ui::text (g, db < -99 ? fr ("\xe2\x88\x92\xe2\x88\x9e") : num (db, 1), { cx - 24, 278, 48, 18 }, 12.0f, 2, centred);
    };
    level ((float) display.getX() + 30, meterIn, "in");
    level ((float) display.getRight() - 30, meterOut, "out");

    // ---- what the plugin does, one row each: how much right now (number and bar, 12 dB wide), the held maximum (number and tick)
    const char* name[2] = { "Or", "Écrêtage" };
    const char* what[2] = { "remonte les passages faibles", "retiré aux crêtes" };
    for (int k = 0; k < ms::Engine::numStages; ++k)
    {
        const auto r = maxRect[k].toFloat();
        const float sign = k == 0 ? 1.0f : -1.0f, mx = e.maxDb[k].load();
        auto dbText = [sign] (float v) { return v < 0.05f ? String ("0 dB") : num (sign * v, 1, true) + " dB"; };
        ui::text (g, fr (name[k]), r.withHeight (26), 20.0f, 3);
        ui::text (g, dbText (stageNow[k].v), r.withHeight (26), 24.0f, 3, Justification::centredRight, ui::deep);
        ui::text (g, fr (what[k]), r.withTrimmedTop (28).withHeight (18), 14.0f, 2);
        ui::text (g, "max " + dbText (mx), r.withTrimmedTop (28).withHeight (18), 14.0f, 2, Justification::centredRight);   // click to reset
        const auto bar = r.withTrimmedTop (55).withHeight (14);
        auto width = [&] (float v) { return bar.getWidth() * jlimit (0.0f, 1.0f, v / 12.0f); };
        g.setColour (ui::ink.withAlpha (0.13f));
        g.fillRoundedRectangle (bar, 7.0f);
        g.setColour (ui::deep);
        if (stageNow[k].v > 0.05f) g.fillRoundedRectangle (bar.withWidth (jmax (14.0f, width (stageNow[k].v))), 7.0f);
        if (mx > 0.05f) g.fillRect (bar.getX() + jmin (bar.getWidth() - 2.0f, width (mx)), bar.getY() - 3.0f, 2.0f, 20.0f);
    }

    // ---- result
    const float x = (float) display.getX() + 18, w = (float) display.getWidth() - 36;
    g.setColour (ui::ink.withAlpha (0.18f));
    g.fillRect (x, 308.0f, w, 1.0f);
    const Rectangle<float> a (x, 317, w * 0.5f, 18), b = a.translated (w * 0.5f, 0);
    auto level2 = [] (float v) { return v < -99 ? fr ("\xe2\x88\x92\xe2\x88\x9e") : num (v, 1) + " dB"; };
    ui::text (g, fr ("crête de sortie, instant"), a, 13.5f, 2, centred);
    ui::text (g, level2 (outNow), a.translated (0, 19).withHeight (26), 21.0f, 3, centred, ui::deep);
    ui::text (g, fr ("max (clic : remise à zéro)"), b, 13.5f, 2, centred);
    ui::text (g, level2 (e.outMaxDb.load()), b.translated (0, 19).withHeight (26), 21.0f, 3, centred, ui::deep);
}

void MasseView::paint (juce::Graphics& g)
{
    ui::drawBackground (g, getLocalBounds().toFloat());
    ui::wordmark (g, "masse");
    ui::knobCaption (g, driveKnob.slider, driveKnob.title, paramText ("drive"));
    for (auto* k : { &shapeKnob, &detailKnob, &goldKnob, &ceilKnob })
        ui::knobCaption (g, k->slider, k->title, paramText (k->paramId), 78);
    drawAnalysis (g);
    ui::segment (g, linkTrack, "drive", false);
    ui::segment (g, ceilTrack, "plafond", false);
    ui::segment (g, listenTrack, fr ("écoute"), false);
}
