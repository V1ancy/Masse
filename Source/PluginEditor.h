#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Look.h"

// The whole interface at a fixed base size; the editor scales it.
class MasseView : public juce::Component, private juce::Timer
{
public:
    explicit MasseView (MasseProcessor&);
    ~MasseView() override;
    static constexpr int baseW = 860, baseH = 470;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        std::unique_ptr<SliderAtt> att;
        juce::String paramId, title;
    };

    void timerCallback() override;
    void setupKnob (Knob&, const juce::String& paramId, const juce::String& title, const juce::String& tip);
    void setParam (const juce::String& id, float value);
    float param (const juce::String& id) const;
    juce::String paramText (const juce::String& id) const;

    void drawAnalysis (juce::Graphics&);

    MasseProcessor& proc;
    WashLookAndFeel lnf;

    Knob driveKnob, shapeKnob, detailKnob, goldKnob, ceilKnob;

    juce::ComboBox presetBox;
    juce::TextButton abBtn[2], copyBtn, bypassBtn { "bypass" };
    juce::ToggleButton tipsBtn, strictBtn, linkBtn, matchBtn, deltaBtn;
    std::unique_ptr<ButtonAtt> tipsAtt, strictAtt, linkAtt, matchAtt, deltaAtt, bypassAtt;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;

    juce::Rectangle<int> display { 412, 62, 424, 314 }, ceilTrack, linkTrack, listenTrack;

    // smoothed values for display
    float meterIn = -100, meterOut = -100;
    // instant value for the eye: rises at once, stays 0.4 s, then falls
    struct Hold
    {
        float v = 0; int wait = 0;
        void push (float now) { if (now >= v) { v = now; wait = 12; } else if (wait > 0) --wait; else v = std::max (now, v * 0.75f - 0.02f); }
    };
    Hold stageNow[ms::Engine::numStages];
    float outNow = -100; int outWait = 0;
    juce::Rectangle<int> maxRect[ms::Engine::numStages], outMaxRect;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasseView)
};

// Resizable editor: keeps the aspect ratio and scales the view.
class MasseEditor : public juce::AudioProcessorEditor
{
public:
    explicit MasseEditor (MasseProcessor& p) : AudioProcessorEditor (&p), proc (p), view (p)
    {
        // read the saved scale first: setResizeLimits() triggers a resize that must not overwrite it
        const float scale = juce::jlimit (0.6f, 1.6f, proc.uiScale);
        addAndMakeVisible (view);
        setResizable (true, true);
        setResizeLimits ((int) (MasseView::baseW * 0.6f), (int) (MasseView::baseH * 0.6f),
                         (int) (MasseView::baseW * 1.6f), (int) (MasseView::baseH * 1.6f));
        if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) MasseView::baseW / MasseView::baseH);
        setSize ((int) std::round (MasseView::baseW * scale), (int) std::round (MasseView::baseH * scale));
        ready = true;
    }

    void resized() override
    {
        const float s = (float) getWidth() / (float) MasseView::baseW;
        view.setTransform (juce::AffineTransform::scale (s));
        if (ready) proc.uiScale = s;
    }

    bool ready = false;
    MasseProcessor& proc;
    MasseView view;
};
