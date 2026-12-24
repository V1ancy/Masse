#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

// French number format with a real minus sign: "−1,5"
juce::String num (float v, int decimals, bool plus = false)
{
    if (std::abs (v) < 0.5f * std::pow (10.0f, (float) -decimals)) v = 0.0f;
    auto s = juce::String (std::abs (v), decimals).replaceCharacter ('.', ',');
    if (v < 0) return u8 ("\xe2\x88\x92") + s;
    return (plus && v > 0 ? "+" : "") + s;
}

float parseNum (const juce::String& t)
{
    auto s = t.replace (u8 ("\xe2\x88\x92"), "-").replaceCharacter (',', '.').retainCharacters ("+-.0123456789");
    return s.getFloatValue();
}
}

MasseProcessor::MasseProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout MasseProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto db = [] (bool plus)
    {
        return AudioParameterFloatAttributes().withLabel ("dB")
                   .withStringFromValueFunction ([plus] (float v, int) { return num (v, 1, plus) + " dB"; })
                   .withValueFromStringFunction ([] (const String& t) { return parseNum (t); });
    };
    auto pct = AudioParameterFloatAttributes().withLabel ("%")
                   .withStringFromValueFunction ([] (float v, int) { return num (v, 0) + " %"; })
                   .withValueFromStringFunction ([] (const String& t) { return parseNum (t); });
    NormalisableRange<float> ceil (-12.0f, 0.0f, 0.1f); ceil.setSkewForCentre (-3.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "drive", 1 }, "Drive", NormalisableRange<float> (0, 24, 0.1f), 3.0f, db (true)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "shape", 1 }, "Forme (doux > dur)", NormalisableRange<float> (0, 100, 1), 75.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "detail", 1 }, u8 ("D\xc3\xa9tail"), NormalisableRange<float> (0, 100, 1), 70.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "gold", 1 }, "Or", NormalisableRange<float> (0, 6, 0.1f), 0.0f, db (true)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "ceiling", 1 }, "Plafond", ceil, -0.3f, db (false)));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "strict", 1 }, "Plafond strict", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "link", 1 }, u8 ("Drive li\xc3\xa9"), false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "match", 1 }, u8 ("Volume \xc3\xa9gal"), false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "delta", 1 }, "Delta", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "tips", 1 }, "Tips", true));
    return layout;
}

void MasseProcessor::updateEngineParams()
{
    auto v = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    ms::Engine::Params p;
    p.driveDb = v ("drive"); p.shape = v ("shape"); p.detail = v ("detail"); p.goldDb = v ("gold"); p.ceilingDb = v ("ceiling");
    p.strict = v ("strict") > 0.5;
    p.link = v ("link") > 0.5;
    p.match = v ("match") > 0.5;
    p.delta = v ("delta") > 0.5;
    p.bypass = v ("bypass") > 0.5;
    engine.setParams (p);
}

void MasseProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    updateEngineParams();
    setLatencySamples (engine.latency());
}

bool MasseProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void MasseProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() < 2) return;
    updateEngineParams();
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
}

void MasseProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("editorScale", uiScale, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void MasseProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            uiScale = juce::jlimit (0.6f, 1.6f, (float) (double) state.getProperty ("editorScale", 1.0));
            apvts.replaceState (state);
        }
}

juce::StringArray MasseProcessor::presetNames()
{
    return { u8 ("D\xc3\xa9" "faut"), u8 ("Master l\xc3\xa9" "ger"), "Club fort", "Club dense", "Bus batterie", "Basse / 808" };
}

void MasseProcessor::applyPreset (int index)
{
    auto set = [this] (const juce::String& id, float value)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
            prm->endChangeGesture();
        }
    };

    // start from defaults (keeps Tips and Bypass as they are)
    for (auto* p : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (ranged->getParameterID() != "tips" && ranged->getParameterID() != "bypass")
            {
                ranged->beginChangeGesture();
                ranged->setValueNotifyingHost (ranged->getDefaultValue());
                ranged->endChangeGesture();
            }

    switch (index)
    {
        case 1: set ("drive", 2.0f); set ("shape", 60.0f); set ("detail", 85.0f); break;
        case 2: set ("drive", 8.0f); set ("shape", 90.0f); set ("detail", 65.0f); break;
        case 3: set ("drive", 6.0f); set ("detail", 80.0f); set ("gold", 2.5f); break;
        case 4: set ("drive", 6.0f); set ("shape", 100.0f); set ("detail", 50.0f); break;
        case 5: set ("drive", 6.0f); set ("shape", 30.0f); set ("detail", 70.0f); break;
        default: break;
    }
}

void MasseProcessor::selectAB (int slot)
{
    if (slot == currentAB) return;
    abState[currentAB] = apvts.copyState();
    if (abState[slot].isValid())
    {
        const bool tips = apvts.getRawParameterValue ("tips")->load() > 0.5f;
        apvts.replaceState (abState[slot].createCopy());
        if (auto* t = apvts.getParameter ("tips")) t->setValueNotifyingHost (tips ? 1.0f : 0.0f);
    }
    currentAB = slot;
}

void MasseProcessor::copyToOtherSlot()
{
    abState[1 - currentAB] = apvts.copyState();
}

juce::AudioProcessorEditor* MasseProcessor::createEditor() { return new MasseEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MasseProcessor(); }
