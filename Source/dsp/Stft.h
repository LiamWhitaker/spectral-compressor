#pragma once

#include <juce_dsp/juce_dsp.h>

#include <complex>
#include <memory>
#include <vector>

namespace spectral
{
    // One analysis frame, handed to a FrameHandler once per hop.
    struct Frame
    {
        // Spectrum of each main channel, [channel][bin]. Edit in place to change the output.
        std::complex<float>* const* main;
        int numChannels;

        // Spectrum of the sidechain ("key"), summed to mono, [bin]. Read only.
        // All zeros when there's no sidechain.
        const std::complex<float>* key;

        // Bins per spectrum: fftSize / 2 + 1, from 0 Hz up to Nyquist.
        int numBins;
    };

    // Whatever processes the spectra (e.g. the ducking). Called on the audio thread, so it must
    // not allocate, lock or block.
    class FrameHandler
    {
    public:
        virtual ~FrameHandler() = default;

        virtual void processFrame (Frame& frame) noexcept = 0;
    };

    // Short-time Fourier transform with overlap-add resynthesis.
    //
    // Audio is cut into overlapping frames (Hann window, 75% overlap). Each frame is transformed
    // to a spectrum, handed to a FrameHandler, transformed back, windowed again and added into
    // the output. With no handler (or one that changes nothing) the output is the input delayed
    // by exactly getLatencySamples().
    //
    // The host's block size doesn't have to relate to the frame size: samples go through
    // internal circular buffers and a frame is processed every hopSize samples.
    //
    // The FFT size is set at run time (prepare), so it can become a user option later.
    class Stft
    {
    public:
        // The FFT order (size = 2^order) to use at a sample rate: 1024 at 44.1/48 kHz, scaled
        // with the rate so a frame always covers about the same time (~21 ms).
        static int fftOrderForSampleRate (double sampleRate) noexcept;

        // Allocates everything. Call before processing (from prepareToPlay), never on the audio
        // thread.
        void prepare (int fftOrder, int maxChannels);

        // Clears all audio history.
        void reset() noexcept;

        int getFftSize() const noexcept { return fftSize; }
        int getHopSize() const noexcept { return hopSize; }
        int getNumBins() const noexcept { return fftSize / 2 + 1; }
        int getLatencySamples() const noexcept { return fftSize; }

        // Sum of the analysis window. A sine of amplitude A on a bin centre shows up in that bin
        // with magnitude A * getWindowSum() / 2, which is what level measurements calibrate by.
        float getWindowSum() const noexcept { return windowSum; }

        // Processes one block. main is processed in place (up to maxChannels channels) and comes
        // out delayed by getLatencySamples(). key is the sidechain: any number of channels,
        // including none. Both must have the same number of samples.
        void process (
            juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>& key, FrameHandler* handler) noexcept;

    private:
        void processFrame (int numChannels, FrameHandler* handler) noexcept;

        std::unique_ptr<juce::dsp::FFT> fft;
        int fftSize     = 0;
        int hopSize     = 0;
        int mask        = 0; // fftSize - 1, for wrapping circular buffer indices
        int maxChannels = 0;

        int writePos   = 0; // where the next sample goes in the circular buffers
        int hopCounter = 0; // samples since the last frame

        std::vector<float> window;
        float outputScale = 1.0f; // undoes the gain of overlapping windows
        float windowSum   = 0.0f;

        juce::AudioBuffer<float> input;  // circular: last fftSize input samples per channel
        juce::AudioBuffer<float> output; // circular: overlap-add accumulator per channel
        std::vector<float> keyInput;     // circular: last fftSize mono sidechain samples

        // FFT workspaces, 2 * fftSize floats each (JUCE's in-place real FFT needs the room).
        juce::AudioBuffer<float> mainFft;
        std::vector<float> keyFft;
        std::vector<std::complex<float>*> mainBins; // per-channel views into mainFft
    };
}
