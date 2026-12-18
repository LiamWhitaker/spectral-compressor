#include "SpectrumTap.h"

#include <algorithm>

namespace spectral
{
    void SpectrumTap::setLayout (const BandLayout& layout) noexcept
    {
        const int n = std::min (layout.numBands(), maxBands);
        for (int b = 0; b < n; ++b)
            centres[(size_t) b].store (layout.bands()[(size_t) b].centreHz, std::memory_order_relaxed);
        bandCount.store (n, std::memory_order_relaxed);
        resetLevels();
    }

    void SpectrumTap::record (int band, float inputDb, float outputDb, float sidechainDb) noexcept
    {
        if (band < 0 || band >= maxBands)
            return;
        raise (levels[input][(size_t) band], inputDb);
        raise (levels[output][(size_t) band], outputDb);
        raise (levels[sidechain][(size_t) band], sidechainDb);
    }

    float SpectrumTap::readAndReset (Signal signal, int band) noexcept
    {
        return levels[(size_t) signal][(size_t) band].exchange (floorDb, std::memory_order_relaxed);
    }

    void SpectrumTap::resetLevels() noexcept
    {
        for (auto& signal : levels)
            for (auto& level : signal)
                level.store (floorDb, std::memory_order_relaxed);
    }

    // Atomic "max": keep the larger of the stored value and db. Lock-free.
    void SpectrumTap::raise (std::atomic<float>& value, float db) noexcept
    {
        float current = value.load (std::memory_order_relaxed);
        while (db > current && ! value.compare_exchange_weak (current, db, std::memory_order_relaxed))
        {
        }
    }
}
