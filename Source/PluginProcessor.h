#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Conductor.h"
#include "Presets.h"

class MaestroProcessor : public juce::AudioProcessor
{
public:
    MaestroProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Maestro"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // your own sounds, one per channel (call from the message thread)
    bool loadUserSample (int channel, const juce::File& file);
    juce::String userSampleName (int channel) const { return userFiles[(size_t) channel].getFileNameWithoutExtension(); }

    juce::AudioProcessorValueTreeState apvts;
    Pattern pattern;
    Conductor conductor;
    double lastBlockMs = 0.0;   // to spot Logic having stopped running us
    std::atomic<int> presetVersion { 0 };   // bumps when a saved setup is loaded, so the screen refreshes

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    ConductorSettings readSettings() const;
    void loadVoice();

    std::array<std::atomic<float>*, Params::count> raw {};
    juce::AudioFormatManager formats;
    std::array<juce::File, 3> userFiles;
    std::vector<std::unique_ptr<SampleData>> keepAlive;   // loaded samples stay alive while the plugin lives

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MaestroProcessor)
};
