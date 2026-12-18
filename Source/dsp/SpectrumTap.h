#pragma once

#include "BandLayout.h"

#include <array>
#include <atomic>

namespace spectral
{
    // Hands per-band levels from the audio thread to the UI, for the spectrum display.
    //
    // The audio thread records each band's input, output and sidechain level every frame; the
    // UI reads them ~30 times a second. Each value keeps the loudest level recorded since the
    // last read, so short peaks between two reads aren't lost.
    //
    // Everything lives in fixed-size arrays of atomics, allocated once and never resized, so the
    // UI can read safely at any time, even while the host re-prepares the plugin and the band
    // layout changes. (A layout change can make one read a mix of old and new bands; the
    // display just shows that for one frame.)
    class SpectrumTap
    {
    public:
        // More than enough: 1/6-octave bands from 20 Hz up to 96 kHz (192 kHz sample rate) is ~75.
        static constexpr int maxBands = 128;

        // Reported for silence and for bands with nothing recorded since the last read.
        static constexpr float floorDb = -120.0f;

        enum Signal
        {
            input,
            output,
            sidechain,
            numSignals
        };

        SpectrumTap() { resetLevels(); }

        // Not on the audio thread's hot path: call when the band layout changes (prepare).
        void setLayout (const BandLayout& layout) noexcept;

        // Audio thread, once per band per frame.
        void record (int band, float inputDb, float outputDb, float sidechainDb) noexcept;

        // UI thread.
        int numBands() const noexcept { return bandCount.load (std::memory_order_relaxed); }
        float centreHz (int band) const noexcept { return centres[(size_t) band].load (std::memory_order_relaxed); }

        // The loudest level recorded since the last call, then resets it to floorDb.
        float readAndReset (Signal signal, int band) noexcept;

    private:
        void resetLevels() noexcept;
        static void raise (std::atomic<float>& value, float db) noexcept;

        std::atomic<int> bandCount { 0 };
        std::array<std::atomic<float>, maxBands> centres {};
        std::array<std::array<std::atomic<float>, maxBands>, numSignals> levels {};
    };
}
