#pragma once

#include "BandLayout.h"
#include "SpectrumTap.h"
#include "Stft.h"

#include <vector>

namespace spectral
{
    // The spectral compressor: ducks each band of the main signal according to how loud the
    // sidechain (key) is in that same band.
    //
    // Every frame, for each band:
    //   level  = the key's average power per bin in the band, in dB (a full-scale sine reads 0 dB)
    //   target = max(0, level - threshold) * (1 - 1/ratio)    gain reduction in dB, hard knee
    //   GR     = target, smoothed over time (attack while rising, release while falling)
    // Bands whose centre is outside the sidechain high-pass/low-pass range are treated as silent
    // in the key, so they never duck. The per-band gain is then interpolated across the bins
    // (in octaves) so neighbouring bins don't step, and applied to every main channel.
    //
    // The main signal's own level doesn't affect the result.
    class SpectralDucker : public FrameHandler
    {
    public:
        struct Parameters
        {
            float thresholdDb = -30.0f;
            float ratio       = 4.0f;
            float attackMs    = 20.0f;
            float releaseMs   = 150.0f;
            float highpassHz  = 100.0f;   // key bands below this don't drive the ducking
            float lowpassHz   = 10000.0f; // key bands above this don't drive the ducking
        };

        // Allocates. Call from prepareToPlay, after the Stft is prepared, never on the audio thread.
        void prepare (const Stft& stft, double sampleRate);
        void reset() noexcept;

        // Cheap; call once per block from the audio thread before Stft::process.
        void setParameters (const Parameters& p) noexcept;

        void processFrame (Frame& frame) noexcept override;

        const BandLayout& layout() const noexcept { return bands; }

        // Current smoothed gain reduction per band, in dB (>= 0). Audio thread only for now.
        float gainReductionDb (int band) const noexcept { return reductionDb[(size_t) band]; }

        // Optional: where to send per-band levels for the spectrum display. Set it before
        // prepare(), which also tells the tap the band layout. nullptr (the default) skips the
        // extra measuring.
        void setTap (SpectrumTap* t) noexcept { tap = t; }

    private:
        BandLayout bands;
        Parameters params;
        double frameRate   = 0.0;  // frames per second (sampleRate / hopSize)
        float powerScale   = 1.0f; // |X|^2 -> power, calibrated so a full-scale sine is 0 dB
        float attackCoeff  = 0.0f;
        float releaseCoeff = 0.0f;

        std::vector<float> reductionDb; // smoothed, per band
        std::vector<float> binGain;     // linear, per bin (workspace)

        float levelDb (
            const std::complex<float>* const* spectra, int numChannels, const BandLayout::Band& band) const noexcept;

        SpectrumTap* tap = nullptr;
        std::vector<float> keyLevelDb;   // per band, this frame (only filled when tap is set)
        std::vector<float> inputLevelDb; // per band, this frame (only filled when tap is set)
    };
}
