#include "PluginProcessor.h"

using F = juce::AudioParameterFloat;
using C = juce::AudioParameterChoice;
using Bp = juce::AudioParameterBool;

static juce::StringArray noteNames() { return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; }

juce::AudioProcessorValueTreeState::ParameterLayout BochkaProcessor::layout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto pct = juce::AudioParameterFloatAttributes().withLabel ("%");
    auto ms = juce::AudioParameterFloatAttributes().withLabel ("ms");
    auto db = juce::AudioParameterFloatAttributes().withLabel ("dB");
    auto st = juce::AudioParameterFloatAttributes().withLabel ("st");
    auto hz = juce::AudioParameterFloatAttributes().withLabel ("Hz");
    // Key
    p.push_back (std::make_unique<C> (juce::ParameterID { "key", 1 }, "Key", noteNames(), 10));          // A#
    p.push_back (std::make_unique<C> (juce::ParameterID { "octave", 1 }, "Key Octave", juce::StringArray { "0", "1", "2" }, 1));
    // Punch
    p.push_back (std::make_unique<F> (juce::ParameterID { "punch", 1 }, "Punch", juce::NormalisableRange<float> (-24.f, 12.f, 0.1f), 4.1f, db));
    p.push_back (std::make_unique<F> (juce::ParameterID { "punchLen", 1 }, "Punch Length", juce::NormalisableRange<float> (5.f, 200.f, 0.1f, 0.5f), 15.f, ms));
    p.push_back (std::make_unique<F> (juce::ParameterID { "punchFade", 1 }, "Punch Fade", juce::NormalisableRange<float> (5.f, 150.f, 0.1f, 0.5f), 35.f, ms));
    p.push_back (std::make_unique<F> (juce::ParameterID { "punchCut", 1 }, "Punch Cut", juce::NormalisableRange<float> (0.f, 100.f, 0.1f), 100.f, pct));
    // Rumble
    p.push_back (std::make_unique<F> (juce::ParameterID { "rumble", 1 }, "Rumble", juce::NormalisableRange<float> (0.f, 150.f, 0.1f), 100.f, pct));
    p.push_back (std::make_unique<F> (juce::ParameterID { "body", 1 }, "Body (Classico-Pieno)", juce::NormalisableRange<float> (0.f, 100.f, 0.1f), 0.f, pct));
    p.push_back (std::make_unique<F> (juce::ParameterID { "rumbleSize", 1 }, "Rumble Size", juce::NormalisableRange<float> (0.f, 100.f, 0.1f), 50.f, pct));
    p.push_back (std::make_unique<F> (juce::ParameterID { "rumbleDrive", 1 }, "Rumble Drive", juce::NormalisableRange<float> (0.f, 30.f, 0.1f), 14.f, db));
    p.push_back (std::make_unique<F> (juce::ParameterID { "rumbleTone", 1 }, "Rumble Tone", juce::NormalisableRange<float> (120.f, 1200.f, 1.f, 0.5f), 320.f, hz));
    p.push_back (std::make_unique<F> (juce::ParameterID { "duck", 1 }, "Duck", juce::NormalisableRange<float> (0.f, 100.f, 0.1f), 60.f, pct));
    p.push_back (std::make_unique<F> (juce::ParameterID { "pulse", 1 }, "Pulse 1/8", juce::NormalisableRange<float> (0.f, 100.f, 0.1f), 50.f, pct));
    // Move
    p.push_back (std::make_unique<F> (juce::ParameterID { "move", 1 }, "Move", juce::NormalisableRange<float> (0.f, 300.f, 0.1f), 100.f, pct));
    p.push_back (std::make_unique<F> (juce::ParameterID { "arc", 1 }, "Pitch Arc", juce::NormalisableRange<float> (-6.f, 6.f, 0.01f), 1.2f, st));
    p.push_back (std::make_unique<F> (juce::ParameterID { "bounce", 1 }, "Bounce 1/8", juce::NormalisableRange<float> (0.f, 6.f, 0.01f), 1.5f, st));
    p.push_back (std::make_unique<F> (juce::ParameterID { "shift", 1 }, "Shift", juce::NormalisableRange<float> (0.f, 100.f, 0.01f), 49.35f, pct));
    // Sub
    p.push_back (std::make_unique<F> (juce::ParameterID { "sub", 1 }, "Sub", juce::NormalisableRange<float> (0.f, 200.f, 0.1f), 100.f, pct));
    p.push_back (std::make_unique<F> (juce::ParameterID { "subDirect", 1 }, "Sub Fixed", juce::NormalisableRange<float> (0.f, 200.f, 0.1f), 100.f, pct));
    p.push_back (std::make_unique<F> (juce::ParameterID { "subX", 1 }, "Sub Crossover", juce::NormalisableRange<float> (50.f, 150.f, 1.f), 90.f, hz));
    // Room
    p.push_back (std::make_unique<F> (juce::ParameterID { "room", 1 }, "Room", juce::NormalisableRange<float> (0.f, 150.f, 0.1f), 50.f, pct));
    p.push_back (std::make_unique<C> (juce::ParameterID { "roomType", 1 }, "Room Type", juce::StringArray { "Metal", "Tank", "Pipe", "Container", "Warehouse" }, 0));
    p.push_back (std::make_unique<F> (juce::ParameterID { "roomSize", 1 }, "Room Size", juce::NormalisableRange<float> (0.f, 100.f, 0.1f), 60.f, pct));
    p.push_back (std::make_unique<F> (juce::ParameterID { "roomTune", 1 }, "Room Tune", juce::NormalisableRange<float> (-12.f, 12.f, 0.01f), 0.f, st));
    p.push_back (std::make_unique<Bp> (juce::ParameterID { "roomKeyLock", 1 }, "Room Key Lock", false));
    p.push_back (std::make_unique<C> (juce::ParameterID { "roomFilter", 1 }, "Room Filter", juce::StringArray { "Off", "High Pass", "Band Pass", "Low Pass", "Peak" }, 0));
    p.push_back (std::make_unique<F> (juce::ParameterID { "roomFreq", 1 }, "Room Filter Freq", juce::NormalisableRange<float> (100.f, 8000.f, 1.f, 0.35f), 800.f, hz));
    p.push_back (std::make_unique<F> (juce::ParameterID { "roomQ", 1 }, "Room Filter Q", juce::NormalisableRange<float> (0.3f, 8.f, 0.01f, 0.5f), 1.5f));
    p.push_back (std::make_unique<C> (juce::ParameterID { "roomDrive", 1 }, "Room Drive", juce::StringArray { "Off", "Laser", "Diode", "Fuzz", "Metal Lock", "Sine Fold" }, 0));
    p.push_back (std::make_unique<F> (juce::ParameterID { "roomDriveDb", 1 }, "Room Drive Amount", juce::NormalisableRange<float> (0.f, 30.f, 0.1f), 14.f, db));
    p.push_back (std::make_unique<F> (juce::ParameterID { "width", 1 }, "Room Width", juce::NormalisableRange<float> (0.f, 200.f, 0.1f), 50.f, pct));
    // Out
    p.push_back (std::make_unique<F> (juce::ParameterID { "mix", 1 }, "Mix", juce::NormalisableRange<float> (0.f, 100.f, 0.1f), 100.f, pct));
    p.push_back (std::make_unique<F> (juce::ParameterID { "out", 1 }, "Output", juce::NormalisableRange<float> (-24.f, 12.f, 0.1f), 0.f, db));
    return { p.begin(), p.end() };
}

BochkaProcessor::BochkaProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BOCHKA", layout()) {}

bool BochkaProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return l.getMainInputChannelSet() == out;
}

bochka::Params BochkaProcessor::readParams (double hostBpm)
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    bochka::Params p;
    const int note = (int) v ("key"), oct = (int) v ("octave");
    p.keyHz = (float) (440.0 * std::pow (2.0, ((note + 12 * (oct + 1)) - 69) / 12.0));   // A#1 = 58.27 Hz
    p.bpm = (float) hostBpm;
    p.punchDb = v ("punch"); p.punchFadeMs = v ("punchLen"); p.punchLenMs = v ("punchFade"); p.punchCut = v ("punchCut") * 0.01f;
    p.rumble = v ("rumble") * 0.01f; p.body = v ("body") * 0.01f; p.rumbleSize = v ("rumbleSize") * 0.01f; p.rumbleDriveDb = v ("rumbleDrive");
    p.rumbleLpHz = v ("rumbleTone"); p.duck = v ("duck") * 0.01f; p.pulse = v ("pulse") * 0.01f;
    p.move = v ("move") * 0.01f; p.arcSt = v ("arc"); p.bounceSt = v ("bounce"); p.shift = v ("shift") * 0.01f;
    p.sub = v ("sub") * 0.01f; p.subDirect = v ("subDirect") * 0.01f; p.subXoverHz = v ("subX");
    p.room = v ("room") * 0.01f; p.roomType = (int) v ("roomType"); p.roomSize = v ("roomSize") * 0.01f; p.roomTuneSt = v ("roomTune");
    p.roomKeyLock = v ("roomKeyLock") > 0.5f; p.roomFilter = (int) v ("roomFilter"); p.roomFreqHz = v ("roomFreq"); p.roomQ = v ("roomQ");
    p.roomDrive = (int) v ("roomDrive"); p.roomDriveDb = v ("roomDriveDb"); p.roomWidth = v ("width") * 0.01f;
    p.mix = v ("mix") * 0.01f; p.outDb = v ("out");
    return p;
}

void BochkaProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, getTotalNumOutputChannels());
    last = readParams (150.0); engine.setParams (last); hasLast = true;
    setLatencySamples (engine.latencySamples());
}

static bool sameParams (const bochka::Params& a, const bochka::Params& b) { return std::memcmp (&a, &b, sizeof (bochka::Params)) == 0; }

void BochkaProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
    double bpm = last.bpm > 0 ? last.bpm : 150.0;
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto b = pos->getBpm()) bpm = *b;
    const auto np = readParams (bpm);
    if (! hasLast || ! sameParams (np, last)) { engine.setParams (np); last = np; hasLast = true; }
    engine.process (buf.getArrayOfWritePointers(), buf.getNumChannels(), buf.getNumSamples());
}

#if ! BOCHKA_NO_WEBVIEW
 #include "WebEditor.h"
juce::AudioProcessorEditor* BochkaProcessor::createEditor() { return new WebEditor (*this); }
#else
juce::AudioProcessorEditor* BochkaProcessor::createEditor() { return new juce::GenericAudioProcessorEditor (*this); }
#endif

// ------------------------------------------------------------------ preset di fabbrica
namespace
{
    struct Preset { const char* name; std::vector<std::pair<const char*, float>> v; };   // valori reali (non normalizzati)
    const std::vector<Preset>& presets()
    {
        static const std::vector<Preset> p = {
            { "INFEED Bochka", {} },
            { "Pieno", { { "body", 100.f } } },
            { "Sul Colpo", { { "shift", 0.f } } },
            { "Steel Tank", { { "roomType", 1.f }, { "room", 60.f } } },
            { "Pipe Echo", { { "roomType", 2.f } } },
            { "Warehouse", { { "roomType", 4.f }, { "width", 120.f } } },
            { "Dry Bochka", { { "room", 0.f } } },
            { "Deep Sub", { { "sub", 150.f }, { "subDirect", 150.f }, { "rumbleTone", 260.f } } },
            { "Wobble", { { "move", 200.f }, { "bounce", 3.f } } },
            { "Key Room", { { "roomKeyLock", 1.f }, { "roomFilter", 2.f }, { "roomFreq", 900.f } } },
            { "Burnt Room", { { "roomDrive", 1.f }, { "roomDriveDb", 14.f }, { "roomFilter", 1.f }, { "roomFreq", 600.f } } },
            { "Wide", { { "width", 150.f } } },
        };
        return p;
    }
}
int BochkaProcessor::numPresets() { return (int) presets().size(); }
juce::String BochkaProcessor::presetName (int i) { return juce::isPositiveAndBelow (i, numPresets()) ? presets()[(size_t) i].name : ""; }
void BochkaProcessor::applyPreset (int i)
{
    if (! juce::isPositiveAndBelow (i, numPresets())) return;
    presetIndex = i;
    for (auto* prm : getParameters())   // prima tutto ai valori di default, poi le differenze del preset
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm)) { r->beginChangeGesture(); r->setValueNotifyingHost (r->getDefaultValue()); r->endChangeGesture(); }
    for (auto& [id, val] : presets()[(size_t) i].v)
        if (auto* r = apvts.getParameter (id)) { r->beginChangeGesture(); r->setValueNotifyingHost (r->convertTo0to1 (val)); r->endChangeGesture(); }
}

void BochkaProcessor::getStateInformation (juce::MemoryBlock& d)
{
    auto st = apvts.copyState(); st.setProperty ("preset", presetIndex, nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, d);
}
void BochkaProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto st = juce::ValueTree::fromXml (*xml);
            presetIndex = juce::jlimit (0, numPresets() - 1, (int) st.getProperty ("preset", 0));
            apvts.replaceState (st);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BochkaProcessor(); }
