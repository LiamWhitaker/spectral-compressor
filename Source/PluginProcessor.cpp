#include "PluginProcessor.h"
#include "PluginEditor.h"

WebGainProcessor::WebGainProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    gainDbParam = apvts.getRawParameterValue ("gain");
}

juce::AudioProcessorValueTreeState::ParameterLayout WebGainProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "gain", 1 },
        "Gain",
        juce::NormalisableRange<float> (-60.0f, 12.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    return layout;
}

void WebGainProcessor::prepareToPlay (double sampleRate, int)
{
    // Ramp over 50 ms so knob moves don't click.
    smoothedGain.reset (sampleRate, 0.05);
    smoothedGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainDbParam->load()));
}

bool WebGainProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
           && out == layouts.getMainInputChannelSet();
}

void WebGainProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // Real-time thread: no allocation, no locks, no I/O in here.
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    smoothedGain.setTargetValue (juce::Decibels::decibelsToGain (gainDbParam->load()));

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    recordPeaks (Meter::input, buffer); // before the gain is applied

    for (int i = 0; i < numSamples; ++i)
    {
        const float g = smoothedGain.getNextValue();
        for (int ch = 0; ch < numChannels; ++ch)
            buffer.getWritePointer (ch)[i] *= g;
    }

    recordPeaks (Meter::output, buffer); // after
}

// Record the loudest sample per channel. A mono track feeds both sides.
void WebGainProcessor::recordPeaks (Meter meter, const juce::AudioBuffer<float>& buffer) noexcept
{
    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() == 0)
        return;

    const float left  = buffer.getMagnitude (0, 0, numSamples);
    const float right = buffer.getNumChannels() > 1 ? buffer.getMagnitude (1, 0, numSamples) : left;
    raisePeak (peaks[peakIndex (meter, 0)], left);
    raisePeak (peaks[peakIndex (meter, 1)], right);
}

// Keep the largest value seen since the UI last read it (atomic "max"), so a short
// peak between two UI updates isn't lost. Lock-free, so fine on the audio thread.
void WebGainProcessor::raisePeak (std::atomic<float>& peak, float value) noexcept
{
    float current = peak.load (std::memory_order_relaxed);
    while (value > current && ! peak.compare_exchange_weak (current, value, std::memory_order_relaxed))
    {
    }
}

juce::AudioProcessorEditor* WebGainProcessor::createEditor()
{
    return new WebGainEditor (*this);
}

void WebGainProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void WebGainProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

// Entry point the host calls to create the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new WebGainProcessor();
}
