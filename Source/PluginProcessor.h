#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class WebGainProcessor : public juce::AudioProcessor
{
public:
    WebGainProcessor();
    ~WebGainProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Parameters live here. The editor attaches to them by ID.
    juce::AudioProcessorValueTreeState apvts;

    // Output level metering. The audio thread records the loudest sample it has seen;
    // the UI timer calls this to read that peak (linear, 0..1+) and reset it.
    // channel: 0 = left, 1 = right. Lock-free, safe to call from any thread.
    float getAndResetPeak (int channel) noexcept { return peaks[(size_t) channel].exchange (0.0f); }

private:
    std::array<std::atomic<float>, 2> peaks { { { 0.0f }, { 0.0f } } };

    static void raisePeak (std::atomic<float>& peak, float value) noexcept;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    std::atomic<float>* gainDbParam = nullptr;
    juce::SmoothedValue<float> smoothedGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WebGainProcessor)
};
