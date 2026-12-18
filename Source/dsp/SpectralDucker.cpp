#include "SpectralDucker.h"

#include <algorithm>
#include <cmath>

namespace spectral
{
    namespace
    {
        // One-pole smoothing coefficient for a time constant, at a given update rate. After
        // timeMs the smoothed value has covered ~63% of the way to its target.
        float coefficientFor (float timeMs, double updatesPerSecond)
        {
            const double updates = std::max (1.0e-3, (double) timeMs * 0.001 * updatesPerSecond);
            return (float) std::exp (-1.0 / updates);
        }
    }

    void SpectralDucker::prepare (const Stft& stft, double sampleRate)
    {
        const float binHz = (float) (sampleRate / stft.getFftSize());
        bands.build (stft.getNumBins(), binHz);
        frameRate = sampleRate / stft.getHopSize();

        // A sine of amplitude A on a bin centre has magnitude A * windowSum / 2 in that bin.
        // Scale so that A = 1 gives power 1 (0 dB).
        const float fullScale = stft.getWindowSum() / 2.0f;
        powerScale            = 1.0f / (fullScale * fullScale);

        reductionDb.assign ((size_t) bands.numBands(), 0.0f);
        keyLevelDb.assign ((size_t) bands.numBands(), SpectrumTap::floorDb);
        inputLevelDb.assign ((size_t) bands.numBands(), SpectrumTap::floorDb);
        if (tap != nullptr)
            tap->setLayout (bands);
        binGain.assign ((size_t) stft.getNumBins(), 1.0f);
        setParameters (params);
    }

    void SpectralDucker::reset() noexcept
    {
        std::fill (reductionDb.begin(), reductionDb.end(), 0.0f);
    }

    void SpectralDucker::setParameters (const Parameters& p) noexcept
    {
        params       = p;
        attackCoeff  = coefficientFor (p.attackMs, frameRate);
        releaseCoeff = coefficientFor (p.releaseMs, frameRate);
    }

    void SpectralDucker::processFrame (Frame& frame) noexcept
    {
        jassert (frame.numBins == (int) binGain.size()); // prepare() with the same Stft

        const float slope = 1.0f - 1.0f / std::max (1.0f, params.ratio);

        // 1. Per band: key level -> target gain reduction -> smoothed gain reduction.
        for (int b = 0; b < bands.numBands(); ++b)
        {
            const auto& band   = bands.bands()[(size_t) b];
            const float keyDb  = levelDb (&frame.key, 1, band);
            const bool inRange = band.centreHz >= params.highpassHz && band.centreHz <= params.lowpassHz;
            const float target = inRange ? std::max (0.0f, keyDb - params.thresholdDb) * slope : 0.0f;

            float& gr         = reductionDb[(size_t) b];
            const float coeff = target > gr ? attackCoeff : releaseCoeff;
            gr                = target + coeff * (gr - target);

            if (tap != nullptr)
            {
                keyLevelDb[(size_t) b]   = keyDb;
                inputLevelDb[(size_t) b] = levelDb (frame.main, frame.numChannels, band);
            }
        }

        // 2. Per bin: interpolate the reduction between band centres and turn it into a gain.
        const int lastBand = bands.numBands() - 1;
        for (int bin = 0; bin < frame.numBins; ++bin)
        {
            const int lower       = bands.lowerBand (bin);
            const float w         = bands.upperWeight (bin);
            const int upper       = std::min (lower + 1, lastBand);
            const float grDb      = reductionDb[(size_t) lower] * (1.0f - w) + reductionDb[(size_t) upper] * w;
            binGain[(size_t) bin] = std::pow (10.0f, -grDb / 20.0f);
        }

        // 3. Apply the same gains to every main channel (stereo-linked).
        for (int ch = 0; ch < frame.numChannels; ++ch)
            for (int bin = 0; bin < frame.numBins; ++bin)
                frame.main[ch][bin] *= binGain[(size_t) bin];

        // 4. For the spectrum display: each band's level before and after, and the key's.
        if (tap != nullptr)
            for (int b = 0; b < bands.numBands(); ++b)
                tap->record (
                    b,
                    inputLevelDb[(size_t) b],
                    levelDb (frame.main, frame.numChannels, bands.bands()[(size_t) b]),
                    keyLevelDb[(size_t) b]);
    }

    // Average power per bin across a band, averaged over channels, in dB (full-scale sine = 0 dB).
    float SpectralDucker::levelDb (
        const std::complex<float>* const* spectra, int numChannels, const BandLayout::Band& band) const noexcept
    {
        float power = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            for (int bin = band.startBin; bin < band.endBin; ++bin)
                power += std::norm (spectra[ch][bin]); // |X|^2
        power *= powerScale / (float) ((band.endBin - band.startBin) * std::max (1, numChannels));
        return 10.0f * std::log10 (power + 1.0e-12f);
    }
}
