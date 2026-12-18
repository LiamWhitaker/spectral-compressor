#pragma once

#include <vector>

namespace spectral
{
    // Groups FFT bins into log-spaced bands: a fixed number of bands per octave, so the bass and
    // mids (where vocals sit) get as many bands as the treble, rather than a few wide ones.
    //
    // At low frequencies a fraction of an octave is narrower than one FFT bin, so every band is
    // at least minBinsPerBand wide; the lowest bands merge into wider ones. As the FFT size
    // grows, the bins get finer and fewer bands need merging.
    class BandLayout
    {
    public:
        struct Band
        {
            int startBin;   // first bin in the band
            int endBin;     // one past the last bin
            float centreHz; // geometric centre of the band's frequency range
        };

        // numBins: bins per spectrum (fftSize / 2 + 1). binHz: sampleRate / fftSize.
        void build (int numBins, float binHz, int bandsPerOctave = 6, int minBinsPerBand = 2);

        const std::vector<Band>& bands() const noexcept { return bandList; }
        int numBands() const noexcept { return (int) bandList.size(); }

        // For smooth per-bin gains: each bin lies between the centres of two neighbouring bands,
        // lowerBand(bin) and lowerBand(bin) + 1, with upperWeight(bin) (0..1) saying how close it
        // is to the upper one, measured in octaves. Bins below the first centre or above the
        // last use that band alone (weight 0).
        int lowerBand (int bin) const noexcept { return binLowerBand[(size_t) bin]; }
        float upperWeight (int bin) const noexcept { return binUpperWeight[(size_t) bin]; }

    private:
        std::vector<Band> bandList;
        std::vector<int> binLowerBand;
        std::vector<float> binUpperWeight;
    };
}
