// Renders the editor to PNG after running programme material through the full processor (no window needed)
#include "../Source/PluginProcessor.h"
#define private public
#include "../Source/PluginEditor.h"
#undef private
#include <juce_gui_basics/juce_gui_basics.h>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    for (int i = 2; i < argc; ++i)   // parameter=value
        if (const juce::String kv (argv[i]); kv.contains ("="))
            if (auto* prm = static_cast<MasseProcessor*> (p.get())->apvts.getParameter (kv.upToFirstOccurrenceOf ("=", false, false)))
                prm->setValueNotifyingHost (prm->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
    p->setPlayConfigDetails (2, 2, 48000, 512);
    p->prepareToPlay (48000, 512);
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; juce::Random rnd (3);
    double ph = 0, t = 0, hp = 0;
    auto fill = [&]
    {
        for (int i = 0; i < 512; ++i, t += 1.0 / 48000)
        {
            const double tb = std::fmod (t, 0.5);
            ph += 2 * juce::MathConstants<double>::pi * (48.0 + 120.0 * std::exp (-tb * 40.0)) / 48000;
            const double kick = std::exp (-tb * 6.0) * (std::sin (ph) + 0.35 * std::abs (std::sin (ph)));
            const double nz = rnd.nextFloat() - 0.5; hp = 0.5 * (nz - hp);
            const double snare = std::fmod (t + 0.25, 0.5) < 0.12 ? std::exp (-std::fmod (t + 0.25, 0.5) * 30) * nz * 1.5 : 0.0;
            const double mid = 0.18 * std::sin (2 * juce::MathConstants<double>::pi * 220 * t) + 0.08 * std::sin (2 * juce::MathConstants<double>::pi * 660 * t);
            const double v = 0.55 * (kick + snare + mid + 0.15 * hp);
            buf.setSample (0, i, (float) v); buf.setSample (1, i, (float) (v * 0.97));
        }
    };
    for (int blk = 0; blk < 300; ++blk) { fill(); p->processBlock (buf, midi); }
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto& v = static_cast<MasseEditor*> (ed.get())->view;
    for (int k = 0; k < 400; ++k) { fill(); p->processBlock (buf, midi); if (k % 4 == 0) v.timerCallback(); }
    juce::Image img (juce::Image::ARGB, v.getWidth() * 2, v.getHeight() * 2, true);
    { juce::Graphics g (img); g.addTransform (juce::AffineTransform::scale (2.0f)); v.paintEntireComponent (g, true); }
    juce::File out (argc > 1 ? argv[1] : "/tmp/masse_ui.png"); out.deleteFile();
    juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("latency %d\n", p->getLatencySamples());
    ed.reset(); p.reset();
    return 0;
}
