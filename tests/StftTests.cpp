#include "dsp/Stft.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <random>

using Catch::Matchers::WithinAbs;
using spectral::Stft;

namespace
{
    // Feeds `signal` through the STFT in blocks of random size (1..maxBlock samples), the way a
    // host might, and returns the output.
    juce::AudioBuffer<float> runInRandomBlocks (
        Stft& stft, const juce::AudioBuffer<float>& signal, const juce::AudioBuffer<float>& key,
        spectral::FrameHandler* handler, int maxBlock = 700)
    {
        juce::AudioBuffer<float> out (signal);
        std::mt19937 rng (1234);
        std::uniform_int_distribution<int> blockSize (1, maxBlock);

        for (int start = 0; start < out.getNumSamples();)
        {
            const int n = std::min (blockSize (rng), out.getNumSamples() - start);
            juce::AudioBuffer<float> block (out.getArrayOfWritePointers(), out.getNumChannels(), start, n);
            juce::AudioBuffer<float> keyBlock;
            if (key.getNumChannels() > 0)
                keyBlock.setDataToReferTo (
                    const_cast<float* const*> (key.getArrayOfReadPointers()), key.getNumChannels(), start, n);
            stft.process (block, keyBlock, handler);
            start += n;
        }
        return out;
    }

    juce::AudioBuffer<float> noise (int channels, int samples)
    {
        juce::AudioBuffer<float> buffer (channels, samples);
        std::mt19937 rng (42);
        std::uniform_real_distribution<float> dist (-1.0f, 1.0f);
        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < samples; ++i)
                buffer.setSample (ch, i, dist (rng));
        return buffer;
    }

    struct ZeroEverything : spectral::FrameHandler
    {
        void processFrame (spectral::Frame& frame) noexcept override
        {
            for (int ch = 0; ch < frame.numChannels; ++ch)
                std::fill (frame.main[ch], frame.main[ch] + frame.numBins, std::complex<float> {});
        }
    };

    struct CountFrames : spectral::FrameHandler
    {
        int count = 0;
        void processFrame (spectral::Frame&) noexcept override { ++count; }
    };

    // Remembers the loudest key bin of the last frame.
    struct FindKeyPeak : spectral::FrameHandler
    {
        int peakBin = -1;
        void processFrame (spectral::Frame& frame) noexcept override
        {
            float loudest = 0.0f;
            for (int bin = 0; bin < frame.numBins; ++bin)
                if (std::abs (frame.key[bin]) > loudest)
                {
                    loudest = std::abs (frame.key[bin]);
                    peakBin = bin;
                }
        }
    };
}

TEST_CASE ("FFT size follows the sample rate", "[stft]")
{
    CHECK (Stft::fftOrderForSampleRate (44100.0) == 10);  // 1024
    CHECK (Stft::fftOrderForSampleRate (48000.0) == 10);  // 1024
    CHECK (Stft::fftOrderForSampleRate (88200.0) == 11);  // 2048
    CHECK (Stft::fftOrderForSampleRate (96000.0) == 11);  // 2048
    CHECK (Stft::fftOrderForSampleRate (192000.0) == 12); // 4096
}

TEST_CASE ("With no processing, output is the input delayed by the reported latency", "[stft]")
{
    for (int order : { 9, 10, 11 })
    {
        DYNAMIC_SECTION ("FFT size " << (1 << order))
        {
            Stft stft;
            stft.prepare (order, 2);
            const int latency = stft.getLatencySamples();
            REQUIRE (latency == (1 << order));

            const auto in  = noise (2, 20000);
            const auto out = runInRandomBlocks (stft, in, {}, nullptr);

            for (int ch = 0; ch < 2; ++ch)
            {
                for (int i = 0; i < latency; ++i)
                    REQUIRE_THAT (out.getSample (ch, i), WithinAbs (0.0, 1e-6));
                for (int i = latency; i < in.getNumSamples(); ++i)
                    REQUIRE_THAT (out.getSample (ch, i), WithinAbs (in.getSample (ch, i - latency), 1e-4));
            }
        }
    }
}

TEST_CASE ("An impulse comes out exactly getLatencySamples() later", "[stft]")
{
    Stft stft;
    stft.prepare (10, 1);

    juce::AudioBuffer<float> in (1, 4000);
    in.clear();
    in.setSample (0, 100, 1.0f);

    const auto out = runInRandomBlocks (stft, in, {}, nullptr);

    int peak = 0;
    for (int i = 1; i < out.getNumSamples(); ++i)
        if (std::abs (out.getSample (0, i)) > std::abs (out.getSample (0, peak)))
            peak = i;

    CHECK (peak == 100 + stft.getLatencySamples());
    CHECK_THAT (out.getSample (0, peak), WithinAbs (1.0, 1e-4));
}

TEST_CASE ("The handler's changes reach the output", "[stft]")
{
    Stft stft;
    stft.prepare (10, 2);
    ZeroEverything zero;

    const auto out = runInRandomBlocks (stft, noise (2, 10000), {}, &zero);

    CHECK (out.getMagnitude (0, out.getNumSamples()) < 1e-6f);
}

TEST_CASE ("The handler runs once per hop", "[stft]")
{
    Stft stft;
    stft.prepare (10, 2);
    CountFrames counter;

    runInRandomBlocks (stft, noise (2, 10000), {}, &counter);

    CHECK (counter.count == 10000 / stft.getHopSize());
}

TEST_CASE ("The key spectrum shows the sidechain's frequency content", "[stft]")
{
    Stft stft;
    stft.prepare (10, 2);
    FindKeyPeak finder;

    // A stereo sidechain carrying a sine exactly on bin 40.
    const int bin   = 40;
    const int n     = 8000;
    const auto freq = (double) bin / stft.getFftSize(); // cycles per sample
    juce::AudioBuffer<float> key (2, n);
    for (int i = 0; i < n; ++i)
    {
        const auto s = (float) std::sin (juce::MathConstants<double>::twoPi * freq * i);
        key.setSample (0, i, s);
        key.setSample (1, i, s);
    }

    runInRandomBlocks (stft, noise (2, n), key, &finder);

    CHECK (finder.peakBin == bin);
}

TEST_CASE ("reset() clears all history", "[stft]")
{
    Stft stft;
    stft.prepare (10, 1);

    runInRandomBlocks (stft, noise (1, 5000), {}, nullptr);
    stft.reset();

    juce::AudioBuffer<float> silence (1, 3000);
    silence.clear();
    const auto out = runInRandomBlocks (stft, silence, {}, nullptr);

    CHECK (out.getMagnitude (0, out.getNumSamples()) == 0.0f);
}
