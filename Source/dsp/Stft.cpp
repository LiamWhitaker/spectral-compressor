#include "Stft.h"

#include <algorithm>
#include <cmath>

namespace spectral
{
    int Stft::fftOrderForSampleRate (double sampleRate) noexcept
    {
        // 2^10 = 1024 at 48 kHz; one order up per doubling of the sample rate.
        const auto order = 10 + (int) std::lround (std::log2 (sampleRate / 48000.0));
        return std::clamp (order, 8, 14);
    }

    void Stft::prepare (int fftOrder, int numChannels)
    {
        fft         = std::make_unique<juce::dsp::FFT> (fftOrder);
        fftSize     = fft->getSize();
        hopSize     = fftSize / 4; // 75% overlap
        mask        = fftSize - 1;
        maxChannels = numChannels;

        // Periodic Hann window, used for both analysis and synthesis.
        window.resize ((size_t) fftSize);
        for (int i = 0; i < fftSize; ++i)
            window[(size_t) i] =
                0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) fftSize);

        // Every output sample is the sum of fftSize / hopSize overlapping frames, each weighted
        // by window^2 (analysis x synthesis). For a Hann window at 75% overlap that sum is a
        // constant (1.5), so dividing by it makes the round trip exact.
        windowSum          = 0.0f;
        float sumOfSquares = 0.0f;
        for (auto w : window)
        {
            windowSum += w;
            sumOfSquares += w * w;
        }
        outputScale = (float) hopSize / sumOfSquares;

        input.setSize (maxChannels, fftSize);
        output.setSize (maxChannels, fftSize);
        keyInput.resize ((size_t) fftSize);
        mainFft.setSize (maxChannels, 2 * fftSize);
        keyFft.resize ((size_t) (2 * fftSize));
        mainBins.resize ((size_t) maxChannels);

        reset();
    }

    void Stft::reset() noexcept
    {
        input.clear();
        output.clear();
        std::fill (keyInput.begin(), keyInput.end(), 0.0f);
        writePos   = 0;
        hopCounter = 0;
    }

    void Stft::process (
        juce::AudioBuffer<float>& main, const juce::AudioBuffer<float>& key, FrameHandler* handler) noexcept
    {
        jassert (fft != nullptr); // call prepare() first
        jassert (main.getNumChannels() <= maxChannels);
        jassert (key.getNumChannels() == 0 || key.getNumSamples() == main.getNumSamples());

        const int numChannels    = std::min (main.getNumChannels(), maxChannels);
        const int numKeyChannels = key.getNumChannels();
        const float keyScale     = numKeyChannels > 0 ? 1.0f / (float) numKeyChannels : 0.0f;

        for (int i = 0; i < main.getNumSamples(); ++i)
        {
            for (int ch = 0; ch < numChannels; ++ch)
            {
                float* io  = main.getWritePointer (ch);
                float* out = output.getWritePointer (ch);

                // This slot of the accumulator is complete: every frame that overlaps it has
                // been added in. Hand it out and clear it for reuse.
                const float delayed = out[writePos];
                out[writePos]       = 0.0f;
                input.setSample (ch, writePos, io[i]);
                io[i] = delayed;
            }

            float keySample = 0.0f;
            for (int ch = 0; ch < numKeyChannels; ++ch)
                keySample += key.getSample (ch, i);
            keyInput[(size_t) writePos] = keySample * keyScale;

            writePos = (writePos + 1) & mask;

            if (++hopCounter == hopSize)
            {
                hopCounter = 0;
                processFrame (numChannels, handler);
            }
        }
    }

    void Stft::processFrame (int numChannels, FrameHandler* handler) noexcept
    {
        // writePos is now the oldest sample in the circular buffers, so the frame runs from
        // writePos onwards.
        auto analyse = [this] (const float* source, float* fftData)
        {
            for (int i = 0; i < fftSize; ++i)
                fftData[i] = source[(writePos + i) & mask] * window[(size_t) i];
            std::fill (fftData + fftSize, fftData + 2 * fftSize, 0.0f);

            // Leaves fftSize / 2 + 1 complex bins, interleaved as (re, im) pairs.
            fft->performRealOnlyForwardTransform (fftData, true);
        };

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* fftData = mainFft.getWritePointer (ch);
            analyse (input.getReadPointer (ch), fftData);
            // std::complex<float> is guaranteed to have the layout of float[2].
            mainBins[(size_t) ch] = reinterpret_cast<std::complex<float>*> (fftData);
        }
        analyse (keyInput.data(), keyFft.data());

        if (handler != nullptr)
        {
            Frame frame {
                mainBins.data(), numChannels, reinterpret_cast<const std::complex<float>*> (keyFft.data()), getNumBins()
            };
            handler->processFrame (frame);
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* fftData = mainFft.getWritePointer (ch);
            fft->performRealOnlyInverseTransform (fftData);

            // Overlap-add: sample i of this frame lands i samples after the current write
            // position, which is exactly fftSize samples after it went in.
            float* out = output.getWritePointer (ch);
            for (int i = 0; i < fftSize; ++i)
                out[(writePos + i) & mask] += fftData[i] * window[(size_t) i] * outputScale;
        }
    }
}
