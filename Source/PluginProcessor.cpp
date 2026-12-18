#include "PluginProcessor.h"
#include "PluginEditor.h"

WebGainProcessor::WebGainProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          // The second input bus is the sidechain: the signal (e.g. a vocal)
                          // whose spectrum decides where the main input gets ducked.
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    gainDbParam       = apvts.getRawParameterValue ("gain");
    thresholdDbParam  = apvts.getRawParameterValue ("threshold");
    ratioParam        = apvts.getRawParameterValue ("ratio");
    attackMsParam     = apvts.getRawParameterValue ("attack");
    releaseMsParam    = apvts.getRawParameterValue ("release");
    scHighpassHzParam = apvts.getRawParameterValue ("scHighpass");
    scLowpassHzParam  = apvts.getRawParameterValue ("scLowpass");

    ducker.setTap (&spectrumTap);
}

// Parameter IDs are saved in the host's sessions and automation: never rename them. To change
// a parameter's behaviour incompatibly, bump its version number instead.
juce::AudioProcessorValueTreeState::ParameterLayout WebGainProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto add = [&layout] (
                   const char* id,
                   const char* name,
                   juce::NormalisableRange<float>
                       range,
                   float defaultValue,
                   const char* unit,
                   std::optional<float> centre = std::nullopt)
    {
        // Skew so the slider's midpoint lands on `centre`: logarithmic-feeling frequency
        // sliders, and more resolution for short times and low ratios.
        if (centre)
            range.setSkewForCentre (*centre);
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 },
            name,
            range,
            defaultValue,
            juce::AudioParameterFloatAttributes().withLabel (unit)));
    };

    add ("threshold", "Threshold", { -60.0f, 0.0f, 0.1f }, -30.0f, "dB");
    add ("ratio", "Ratio", { 1.0f, 20.0f, 0.01f }, 4.0f, ":1", 4.0f);
    add ("attack", "Attack", { 5.0f, 200.0f, 0.1f }, 20.0f, "ms", 30.0f);
    add ("release", "Release", { 20.0f, 1000.0f, 1.0f }, 150.0f, "ms", 150.0f);
    add ("scHighpass", "Sidechain high-pass", { 20.0f, 2000.0f, 1.0f }, 100.0f, "Hz", 200.0f);
    add ("scLowpass", "Sidechain low-pass", { 1000.0f, 20000.0f, 1.0f }, 10000.0f, "Hz", 4500.0f);
    add ("gain", "Output gain", { -60.0f, 12.0f, 0.1f }, 0.0f, "dB");

    return layout;
}

spectral::SpectralDucker::Parameters WebGainProcessor::readDuckerParameters() const noexcept
{
    spectral::SpectralDucker::Parameters p;
    p.thresholdDb = thresholdDbParam->load();
    p.ratio       = ratioParam->load();
    p.attackMs    = attackMsParam->load();
    p.releaseMs   = releaseMsParam->load();
    p.highpassHz  = scHighpassHzParam->load();
    p.lowpassHz   = scLowpassHzParam->load();
    return p;
}

void WebGainProcessor::prepareToPlay (double sampleRate, int)
{
    // Ramp over 50 ms so knob moves don't click.
    smoothedGain.reset (sampleRate, 0.05);
    smoothedGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainDbParam->load()));

    // The main bus is at most stereo (see isBusesLayoutSupported).
    stft.prepare (spectral::Stft::fftOrderForSampleRate (sampleRate), 2);
    ducker.prepare (stft, sampleRate);
    ducker.setParameters (readDuckerParameters());

    // Tell the host how late our output is, so it can delay every other track to match.
    setLatencySamples (stft.getLatencySamples());
}

bool WebGainProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mono   = juce::AudioChannelSet::mono();
    const auto stereo = juce::AudioChannelSet::stereo();

    // Main bus: mono or stereo, same layout in and out.
    const auto& out = layouts.getMainOutputChannelSet();
    if ((out != mono && out != stereo) || out != layouts.getMainInputChannelSet())
        return false;

    // Sidechain: mono, stereo, or switched off (the plugin then passes audio through).
    if (layouts.inputBuses.size() > 1)
    {
        const auto& sidechain = layouts.getChannelSet (true, 1);
        return sidechain.isDisabled() || sidechain == mono || sidechain == stereo;
    }
    return true;
}

void WebGainProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // Real-time thread: no allocation, no locks, no I/O in here.

    // The host's buffer holds every bus's channels side by side: main first, then the
    // sidechain. Split it into views of each bus. (These don't copy or allocate.)
    // A switched-off sidechain gives a view with no channels.
    auto mainBus      = getBusBuffer (buffer, true, 0);
    auto sidechainBus = getBusBuffer (buffer, true, 1);

    smoothedGain.setTargetValue (juce::Decibels::decibelsToGain (gainDbParam->load()));

    const int numSamples  = mainBus.getNumSamples();
    const int numChannels = mainBus.getNumChannels();

    recordPeaks (Meter::sidechain, sidechainBus);
    recordPeaks (Meter::input, mainBus); // before any processing

    // Duck the main bus, band by band, by the sidechain. With no sidechain connected the key
    // is silent and nothing is ducked.
    ducker.setParameters (readDuckerParameters());
    stft.process (mainBus, sidechainBus, &ducker);

    for (int i = 0; i < numSamples; ++i)
    {
        const float g = smoothedGain.getNextValue();
        for (int ch = 0; ch < numChannels; ++ch)
            mainBus.getWritePointer (ch)[i] *= g;
    }

    recordPeaks (Meter::output, mainBus); // after
}

// Bypassed: no processing, but the audio is still delayed by our latency. The host has already
// delayed every other track to match, so passing the audio straight through would make this
// track early by that much and shift it against the rest of the mix.
void WebGainProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    auto mainBus = getBusBuffer (buffer, true, 0);
    stft.process (mainBus, {}, nullptr);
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
