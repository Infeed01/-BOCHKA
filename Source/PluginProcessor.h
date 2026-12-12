#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "BochkaEngine.h"

class BochkaProcessor : public juce::AudioProcessor
{
public:
    BochkaProcessor();
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "BOCHKA"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return numPresets(); }
    int getCurrentProgram() override { return presetIndex; }
    void setCurrentProgram (int i) override { applyPreset (i); }
    const juce::String getProgramName (int i) override { return presetName (i); }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static int numPresets();
    static juce::String presetName (int i);
    void applyPreset (int i);
    int getPresetIndex() const { return presetIndex; }
    const bochka::Engine& getEngine() const { return engine; }
    double getBpm() const { return last.bpm; }
private:
    int presetIndex = 0;
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    bochka::Params readParams (double hostBpm);
    bochka::Engine engine;
    bochka::Params last;
    bool hasLast = false;
};
