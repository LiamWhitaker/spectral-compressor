#include "dsp/SpectralDucker.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <random>

using Catch::Matchers::WithinAbs;
using spectral::BandLayout;
using spectral::SpectralDucker;
using spectral::Stft;

namespace
{
    constexpr double kSampleRate = 48000.0;

    // A prepared STFT (1024 points) and ducker, plus helpers to feed the ducker synthetic frames.
    struct Fixture
    {
        Stft stft;
        SpectralDucker ducker;
        std::vector<std::complex<float>> key, mainL, mainR;

        Fixture()
        {
            stft.prepare (10, 2);
            ducker.prepare (stft, kSampleRate);
            key.assign ((size_t) stft.getNumBins(), {});
        }

        // Fast attack and release so tests reach steady state quickly, unless a test overrides.
        static SpectralDucker::Parameters params (float thresholdDb, float ratio)
        {
            SpectralDucker::Parameters p;
            p.thresholdDb = thresholdDb;
            p.ratio       = ratio;
            p.attackMs    = 5.0f;
            p.releaseMs   = 5.0f;
            p.highpassHz  = 20.0f;
            p.lowpassHz   = 20000.0f;
            return p;
        }

        int bandContaining (float hz) const
        {
            const int bin = (int) std::lround (hz * stft.getFftSize() / kSampleRate);
            for (int b = 0; b < ducker.layout().numBands(); ++b)
                if (bin < ducker.layout().bands()[(size_t) b].endBin)
                    return b;
            return -1;
        }

        // Sets the key so that `band` measures exactly levelDb (average power per bin).
        void setKeyBand (int band, float levelDb)
        {
            const auto& b         = ducker.layout().bands()[(size_t) band];
            const float magnitude = stft.getWindowSum() / 2.0f * std::pow (10.0f, levelDb / 20.0f);
            for (int bin = b.startBin; bin < b.endBin; ++bin)
                key[(size_t) bin] = { magnitude, 0.0f };
        }

        void silenceKey() { std::fill (key.begin(), key.end(), std::complex<float> {}); }

        // Runs `frames` frames with an all-ones main spectrum. Afterwards mainL holds the gain
        // applied to each bin in the last frame.
        void run (int frames)
        {
            for (int i = 0; i < frames; ++i)
            {
                mainL.assign (key.size(), { 1.0f, 0.0f });
                mainR.assign (key.size(), { 1.0f, 0.0f });
                std::complex<float>* channels[] = { mainL.data(), mainR.data() };
                spectral::Frame frame { channels, 2, key.data(), (int) key.size() };
                ducker.processFrame (frame);
            }
        }

        float gainAtHz (float hz) const
        {
            return std::abs (mainL[(size_t) std::lround (hz * stft.getFftSize() / kSampleRate)]);
        }

        // Frames per second at this FFT size.
        double frameRate() const { return kSampleRate / stft.getHopSize(); }
    };

    float toDb (float gain)
    {
        return 20.0f * std::log10 (gain);
    }
}

TEST_CASE ("Bands are contiguous, cover every bin and are at least two bins wide", "[bands]")
{
    for (int fftSize : { 512, 1024, 2048, 4096 })
    {
        DYNAMIC_SECTION ("FFT size " << fftSize)
        {
            BandLayout layout;
            const int numBins = fftSize / 2 + 1;
            layout.build (numBins, (float) (kSampleRate / fftSize));

            const auto& bands = layout.bands();
            REQUIRE (! bands.empty());
            CHECK (bands.front().startBin == 0);
            CHECK (bands.back().endBin == numBins);
            for (size_t i = 0; i < bands.size(); ++i)
            {
                CHECK (bands[i].endBin - bands[i].startBin >= 2);
                if (i > 0)
                {
                    CHECK (bands[i].startBin == bands[i - 1].endBin);
                    CHECK (bands[i].centreHz > bands[i - 1].centreHz);
                }
            }
        }
    }
}

TEST_CASE ("Bands are log-spaced: the vocal range gets more bands than the high treble", "[bands]")
{
    BandLayout layout;
    layout.build (513, (float) (kSampleRate / 1024));

    int vocal = 0, treble = 0;
    for (const auto& band : layout.bands())
    {
        if (band.centreHz >= 100.0f && band.centreHz < 8000.0f)
            ++vocal;
        else if (band.centreHz >= 8000.0f)
            ++treble;
    }
    CHECK (vocal > 2 * treble);
}

TEST_CASE ("A bigger FFT gives more bands", "[bands]")
{
    BandLayout small, large;
    small.build (513, (float) (kSampleRate / 1024));
    large.build (2049, (float) (kSampleRate / 4096));
    CHECK (large.numBands() > small.numBands());
}

TEST_CASE ("A silent sidechain leaves the main signal untouched", "[ducker]")
{
    Fixture f;
    f.ducker.setParameters (Fixture::params (-60.0f, 20.0f));
    f.run (50);

    for (const auto& bin : f.mainL)
        REQUIRE (std::abs (bin) == 1.0f);
}

TEST_CASE ("Gain reduction follows threshold and ratio", "[ducker]")
{
    Fixture f;
    const int band = f.bandContaining (1000.0f);

    SECTION ("20 dB over the threshold at 2:1 ducks by 10 dB")
    {
        f.ducker.setParameters (Fixture::params (-40.0f, 2.0f));
        f.setKeyBand (band, -20.0f);
        f.run (200);
        CHECK_THAT (f.ducker.gainReductionDb (band), WithinAbs (10.0, 0.01));
    }

    SECTION ("12 dB over the threshold at 4:1 ducks by 9 dB")
    {
        f.ducker.setParameters (Fixture::params (-30.0f, 4.0f));
        f.setKeyBand (band, -18.0f);
        f.run (200);
        CHECK_THAT (f.ducker.gainReductionDb (band), WithinAbs (9.0, 0.01));
    }

    SECTION ("Below the threshold: no reduction")
    {
        f.ducker.setParameters (Fixture::params (-10.0f, 8.0f));
        f.setKeyBand (band, -20.0f);
        f.run (200);
        CHECK (f.ducker.gainReductionDb (band) == 0.0f);
    }

    SECTION ("Ratio 1:1: no reduction")
    {
        f.ducker.setParameters (Fixture::params (-60.0f, 1.0f));
        f.setKeyBand (band, -10.0f);
        f.run (200);
        CHECK (f.ducker.gainReductionDb (band) == 0.0f);
    }
}

TEST_CASE ("Each band ducks only by its own sidechain level", "[ducker]")
{
    Fixture f;
    f.ducker.setParameters (Fixture::params (-40.0f, 2.0f));
    const int band = f.bandContaining (1000.0f);
    f.setKeyBand (band, -20.0f);
    f.run (200);

    // Ducked around 1 kHz...
    CHECK (toDb (f.gainAtHz (1000.0f)) < -5.0f);
    // ...and untouched well away from it.
    CHECK (f.gainAtHz (200.0f) == 1.0f);
    CHECK (f.gainAtHz (5000.0f) == 1.0f);
    for (int b = 0; b < f.ducker.layout().numBands(); ++b)
        if (b != band)
            REQUIRE (f.ducker.gainReductionDb (b) == 0.0f);
}

TEST_CASE ("Bands outside the sidechain filters don't duck", "[ducker]")
{
    Fixture f;
    auto p = Fixture::params (-40.0f, 2.0f);

    SECTION ("High-pass above the band")
    {
        p.highpassHz = 2000.0f;
    }
    SECTION ("Low-pass below the band")
    {
        p.lowpassHz = 500.0f;
    }

    f.ducker.setParameters (p);
    const int band = f.bandContaining (1000.0f);
    f.setKeyBand (band, -10.0f);
    f.run (200);
    CHECK (f.ducker.gainReductionDb (band) == 0.0f);
}

TEST_CASE ("Attack and release follow their time constants", "[ducker]")
{
    Fixture f;
    auto p      = Fixture::params (-40.0f, 2.0f); // 10 dB of reduction at a -20 dB key
    p.attackMs  = 50.0f;
    p.releaseMs = 300.0f;
    f.ducker.setParameters (p);
    const int band = f.bandContaining (1000.0f);

    // After one time constant, a one-pole smoother has covered 1 - 1/e (~63%) of the distance.
    const auto framesFor = [&] (float ms) { return (int) std::lround (ms * 0.001 * f.frameRate()); };

    f.setKeyBand (band, -20.0f);
    f.run (framesFor (p.attackMs));
    CHECK_THAT (f.ducker.gainReductionDb (band), WithinAbs (10.0 * (1.0 - std::exp (-1.0)), 0.3));

    f.run (framesFor (2000.0f)); // settle at 10 dB
    f.silenceKey();
    f.run (framesFor (p.releaseMs));
    CHECK_THAT (f.ducker.gainReductionDb (band), WithinAbs (10.0 * std::exp (-1.0), 0.3));
}

TEST_CASE ("Through the STFT, a sine on the sidechain ducks only its own region", "[ducker][stft]")
{
    Stft stft;
    stft.prepare (10, 2);
    SpectralDucker ducker;
    ducker.prepare (stft, kSampleRate);

    auto p        = SpectralDucker::Parameters {};
    p.thresholdDb = -40.0f;
    p.ratio       = 4.0f;
    ducker.setParameters (p);

    // Main: noise. Sidechain: a -6 dBFS sine at 1 kHz.
    const int n = 48000;
    juce::AudioBuffer<float> main (2, n), key (1, n);
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> dist (-0.5f, 0.5f);
    for (int i = 0; i < n; ++i)
    {
        main.setSample (0, i, dist (rng));
        main.setSample (1, i, dist (rng));
        key.setSample (0, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / kSampleRate));
    }
    stft.process (main, key, &ducker);

    const auto& layout  = ducker.layout();
    const auto bandAtHz = [&] (float hz)
    {
        for (int b = 0; b < layout.numBands(); ++b)
            if (hz * 1024 / kSampleRate < layout.bands()[(size_t) b].endBin)
                return b;
        return -1;
    };

    CHECK (ducker.gainReductionDb (bandAtHz (1000.0f)) > 10.0f);

    // Far from 1 kHz: effectively untouched. Not exactly 0, because the sine starts abruptly at
    // sample 0, and that click briefly ducks every band; after a second of release, what's left
    // is around a thousandth of a dB.
    CHECK (ducker.gainReductionDb (bandAtHz (200.0f)) < 0.01f);
    CHECK (ducker.gainReductionDb (bandAtHz (5000.0f)) < 0.01f);
}

TEST_CASE ("The spectrum tap keeps the loudest value since the last read", "[tap]")
{
    spectral::SpectrumTap tap;
    BandLayout layout;
    layout.build (513, (float) (kSampleRate / 1024));
    tap.setLayout (layout);

    REQUIRE (tap.numBands() == layout.numBands());
    CHECK (tap.centreHz (3) == layout.bands()[3].centreHz);

    tap.record (3, -40.0f, -50.0f, -30.0f);
    tap.record (3, -20.0f, -60.0f, -35.0f);

    CHECK (tap.readAndReset (spectral::SpectrumTap::input, 3) == -20.0f);
    CHECK (tap.readAndReset (spectral::SpectrumTap::output, 3) == -50.0f);
    CHECK (tap.readAndReset (spectral::SpectrumTap::sidechain, 3) == -30.0f);

    // Read again with nothing new recorded: back to the floor.
    CHECK (tap.readAndReset (spectral::SpectrumTap::input, 3) == spectral::SpectrumTap::floorDb);
}

TEST_CASE ("The ducker reports input, output and sidechain levels per band", "[tap][ducker]")
{
    spectral::SpectrumTap tap;
    Fixture f;
    f.ducker.setTap (&tap);
    f.ducker.prepare (f.stft, kSampleRate); // tells the tap the layout
    f.ducker.setParameters (Fixture::params (-40.0f, 2.0f));

    REQUIRE (tap.numBands() == f.ducker.layout().numBands());

    const int keyed = f.bandContaining (1000.0f);
    const int other = f.bandContaining (5000.0f);
    f.setKeyBand (keyed, -20.0f);
    f.run (200);

    // Discard what accumulated while the gain reduction was settling, then measure one frame.
    for (int b = 0; b < tap.numBands(); ++b)
        for (auto s : { spectral::SpectrumTap::input, spectral::SpectrumTap::output, spectral::SpectrumTap::sidechain })
            tap.readAndReset (s, b);
    f.run (1);

    using T              = spectral::SpectrumTap;
    const float keyedIn  = tap.readAndReset (T::input, keyed);
    const float keyedOut = tap.readAndReset (T::output, keyed);
    const float otherIn  = tap.readAndReset (T::input, other);
    const float otherOut = tap.readAndReset (T::output, other);

    CHECK_THAT (tap.readAndReset (T::sidechain, keyed), WithinAbs (-20.0, 0.01));
    CHECK (keyedOut < keyedIn - 5.0f);                // ducked here...
    CHECK_THAT (otherOut, WithinAbs (otherIn, 1e-4)); // ...not here
}
