#include "BandLayout.h"

#include <algorithm>
#include <cmath>

namespace spectral
{
    void BandLayout::build (int numBins, float binHz, int bandsPerOctave, int minBinsPerBand)
    {
        bandList.clear();

        // The first log edge: bands start at 20 Hz, the bottom of the audible range.
        // Everything below that joins the first band.
        const float step = std::pow (2.0f, 1.0f / (float) bandsPerOctave);
        float nextEdgeHz = 20.0f * step;

        int start = 0;
        while (start < numBins)
        {
            // Advance the log edge past the start of this band...
            while (std::lround (nextEdgeHz / binHz) <= start)
                nextEdgeHz *= step;

            // ...then end the band at that edge, but no narrower than minBinsPerBand.
            int end = std::max (start + minBinsPerBand, (int) std::lround (nextEdgeHz / binHz));
            end     = std::min (end, numBins);

            // Don't leave a sliver at the top: fold it into this band.
            if (numBins - end < minBinsPerBand)
                end = numBins;

            // Geometric centre. Bin 0 is 0 Hz, which has no logarithm, so treat the bottom of
            // the first band as half a bin.
            const float lowHz  = std::max ((float) start, 0.5f) * binHz;
            const float highHz = (float) (end - 1) * binHz;
            const float centre = std::sqrt (lowHz * std::max (highHz, lowHz));

            bandList.push_back ({ start, end, centre });
            start = end;
        }

        // Where each bin sits between band centres, measured in octaves (log2).
        binLowerBand.assign ((size_t) numBins, 0);
        binUpperWeight.assign ((size_t) numBins, 0.0f);
        const int lastBand = numBands() - 1;
        int lower          = 0;
        for (int bin = 0; bin < numBins; ++bin)
        {
            const float hz = std::max ((float) bin, 0.5f) * binHz;
            while (lower < lastBand && bandList[(size_t) lower + 1].centreHz <= hz)
                ++lower;

            binLowerBand[(size_t) bin] = lower;
            if (lower < lastBand && hz > bandList[(size_t) lower].centreHz)
            {
                const float a                = std::log2 (bandList[(size_t) lower].centreHz);
                const float b                = std::log2 (bandList[(size_t) lower + 1].centreHz);
                binUpperWeight[(size_t) bin] = (std::log2 (hz) - a) / (b - a);
            }
        }
    }
}
