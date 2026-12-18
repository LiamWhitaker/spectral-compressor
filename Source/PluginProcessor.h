#pragma once

#include "dsp/SpectralDucker.h"
#include "dsp/Stft.h"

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
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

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

    // Level metering. The audio thread records the loudest sample it has seen at each metering
    // point; the UI timer calls getAndResetPeak to read that peak (linear, 0..1+) and reset it.
    // channel: 0 = left, 1 = right. Lock-free, safe to call from any thread.
    enum class Meter
    {
        input     = 0, // main input, before processing
        output    = 1, // main output, after processing
        sidechain = 2, // the sidechain (key) input that drives the ducking
        count
    };

    float getAndResetPeak (Meter meter, int channel) noexcept
    {
        return peaks[peakIndex (meter, channel)].exchange (0.0f);
    }

    // Per-band input/output/sidechain levels for the spectrum display. Safe to read from the
    // UI thread at any time.
    spectral::SpectrumTap& getSpectrumTap() noexcept { return spectrumTap; }

private:
    spectral::SpectrumTap spectrumTap;

    static size_t peakIndex (Meter meter, int channel) noexcept { return (size_t) meter * 2 + (size_t) channel; }

    // Value-initialised, so every peak starts at 0.
    std::array<std::atomic<float>, (size_t) Meter::count * 2> peaks {};

    void recordPeaks (Meter meter, const juce::AudioBuffer<float>& buffer) noexcept;
    static void raisePeak (std::atomic<float>& peak, float value) noexcept;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Spectral processing of the main bus: the STFT cuts it into frames, the ducker turns each
    // frame down band by band according to the sidechain.
    spectral::Stft stft;
    spectral::SpectralDucker ducker;
    spectral::SpectralDucker::Parameters readDuckerParameters() const noexcept;

    std::atomic<float>* gainDbParam       = nullptr;
    std::atomic<float>* thresholdDbParam  = nullptr;
    std::atomic<float>* ratioParam        = nullptr;
    std::atomic<float>* attackMsParam     = nullptr;
    std::atomic<float>* releaseMsParam    = nullptr;
    std::atomic<float>* scHighpassHzParam = nullptr;
    std::atomic<float>* scLowpassHzParam  = nullptr;
    juce::SmoothedValue<float> smoothedGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WebGainProcessor)
};
