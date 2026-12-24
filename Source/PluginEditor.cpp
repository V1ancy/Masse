#include "PluginEditor.h"

using ui::fr; using ui::num;

MasseView::MasseView (MasseProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);

    setupKnob (driveKnob, "drive", "drive",
               fr ("Drive : pousse le son dans l'écrêtage. Monte jusqu'à ce que le kick commence à saturer, puis règle Détail."));
    setupKnob (shapeKnob, "shape", "forme",
               fr ("Forme de l'écrêtage. À droite : dur, le plus de volume et d'impact. À gauche : doux, plus rond et plus chaud, un peu moins fort."));
    setupKnob (detailKnob, "detail", fr ("détail"),
               fr ("Détail : la place gardée sous le plafond pour ce qui est posé sur le kick et la basse (hats, voix, synthés). "
                   "À 0 : écrêteur classique. À 100 : le grave et le médium cèdent, le détail reste entier, avec un peu moins de volume."));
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

    ceilTrack = ui::placeSegment ({ &strictBtn }, 24, 422);
    const int mw = ui::segmentWidth ({ &matchBtn }), dw = ui::segmentWidth ({ &deltaBtn }), x = baseW - 24 - mw - 6 - dw;
    listenTrack = ui::placeSegment ({ &matchBtn }, x, 422);
    ui::placeSegment ({ &deltaBtn }, x + mw + 6, 422);

    for (int k = 0; k < 3; ++k)
        maxRect[k] = juce::Rectangle<float> ((float) display.getCentreX() + (float) (k - 1) * 112.0f - 55.0f, 246.0f, 110.0f, 24.0f).toNearestInt();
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
    for (int k = 0; k < ms::Engine::numStages; ++k)   // light at once, fade over ~0.3 s
        stageLed[k] = std::max (proc.engine.nowDb[k].load(), stageLed[k] * 0.8f);
    repaint (display);
}

void MasseView::mouseDown (const juce::MouseEvent& e)
{
    // click on a MAX value: reset the held maxima
    for (auto& r : maxRect)
        if (r.contains (e.getPosition())) { proc.engine.resetMax = true; return; }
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
        g.setColour (ui::off);
        g.fillRoundedRectangle (bar, 4.0f);
        const float h = bar.getHeight() * jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
        g.setColour (ui::deep);
        if (h > 1.0f) g.fillRoundedRectangle (bar.withTop (bar.getBottom() - jmax (8.0f, h)), 4.0f);
        ui::text (g, db < -99 ? fr ("\xe2\x88\x92\xe2\x88\x9e") : num (db, 1), { cx - 24, 278, 48, 18 }, 12.0f, 2, centred);
    };
    level ((float) display.getX() + 30, meterIn, "in");
    level ((float) display.getRight() - 30, meterOut, "out");

    // ---- three stages: a disc that grows with what is happening right now, the average while it works, the held maximum
    const char* name[3] = { "or", "portes", "écrêtage" };
    const char* sub[3] = { "gain", "place au détail", "le reste" };
    for (int k = 0; k < 3; ++k)
    {
        const float cx = (float) maxRect[k].getCentreX(), x = cx - 56, sign = k == 0 ? 1.0f : -1.0f;
        auto dbText = [sign] (float v) { return v < 0.05f ? String (fr ("–")) : num (sign * v, 1, true) + " dB"; };
        ui::text (g, fr (name[k]), { x, 74, 112, 22 }, 16.0f, 2, centred);
        ui::text (g, fr (sub[k]), { x, 95, 112, 17 }, 13.0f, 1, centred);
        const float a = jlimit (0.0f, 1.0f, stageLed[k] / 6.0f), d = 22.0f + 52.0f * a;       // full at 6 dB
        g.setColour (ui::deep.withAlpha (0.4f + 0.6f * a));
        g.fillEllipse (Rectangle<float> (d, d).withCentre ({ cx, 155 }));
        ui::text (g, "moyenne", { x, 197, 112, 16 }, 12.0f, 1, centred);
        ui::text (g, dbText (e.avgDb[k].load()), { x, 212, 112, 32 }, 24.0f, 2, centred);
        ui::text (g, "max " + dbText (e.maxDb[k].load()), maxRect[k].toFloat(), 14.0f, 2, centred, ui::deep);   // click to reset
    }

    // ---- readouts
    struct Rd { const char* label; String value; };
    const Rd rd[3] = { { "volume", num (e.loudnessDb.load(), 1, true) + " dB" }, { "crest in", num (e.crestInDb.load(), 1) + " dB" },
                       { "crest out", num (e.crestOutDb.load(), 1) + " dB" } };
    g.setColour (ui::ink.withAlpha (0.14f));
    g.fillRect ((float) display.getX() + 18, 306.0f, (float) display.getWidth() - 36, 1.0f);
    for (int i = 0; i < 3; ++i)
    {
        const Rectangle<float> c ((float) maxRect[i].getX(), 316, 110, 17);
        ui::text (g, fr (rd[i].label), c, 13.0f, 1, centred);
        ui::text (g, rd[i].value, c.translated (0, 18).withHeight (24), 17.0f, 2, centred, i == 0 ? ui::deep : ui::ink);
    }
}

void MasseView::paint (juce::Graphics& g)
{
    ui::drawBackground (g, getLocalBounds().toFloat());
    ui::wordmark (g, "masse");
    ui::knobCaption (g, driveKnob.slider, driveKnob.title, paramText ("drive"));
    for (auto* k : { &shapeKnob, &detailKnob, &goldKnob, &ceilKnob })
        ui::knobCaption (g, k->slider, k->title, paramText (k->paramId), 78);
    drawAnalysis (g);
    ui::segment (g, ceilTrack, "plafond", false);
    ui::segment (g, listenTrack, fr ("écoute"), false);
}
