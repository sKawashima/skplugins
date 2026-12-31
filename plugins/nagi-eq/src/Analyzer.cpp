#include "Analyzer.h"

namespace nagi
{

namespace
{
/** 平均を取る幅 (オクターブ) */
constexpr double smoothingOctaves = 1.0 / 6.0;
/** 1 フレームごとに前の値を残す割合 (パワーの指数平均)。ピンクノイズの揺れを抑えて平らに読めるようにする */
constexpr double temporalKeep = 0.85;
} // namespace

Analyzer::Analyzer() = default;

void Analyzer::setDisplayFrequencies (std::vector<float> freqs, double sampleRate)
{
    displayFreqs = std::move (freqs);
    const auto n = displayFreqs.size();
    binLo.assign (n, 0);
    binHi.assign (n, 0);
    tiltDb.assign (n, 0.0f);
    smoothedPower.assign (n, 0.0);
    smoothedDb.assign (n, floorDb);
    peakDb.assign (n, floorDb);

    const double binWidth = sampleRate / fftSize;
    const int maxBin = fftSize / 2 - 1;
    for (size_t i = 0; i < n; ++i)
    {
        const double f = displayFreqs[i];
        const double half = std::pow (2.0, smoothingOctaves / 2.0);
        const int lo = juce::jlimit (1, maxBin, static_cast<int> (std::floor (f / half / binWidth + 0.5)));
        const int hi = juce::jlimit (lo, maxBin, static_cast<int> (std::floor (f * half / binWidth + 0.5)));
        binLo[i] = lo;
        binHi[i] = hi;
        tiltDb[i] = static_cast<float> (3.0 * std::log2 (f / 1000.0));
    }
}

void Analyzer::resetPeak()
{
    std::fill (peakDb.begin(), peakDb.end(), floorDb);
}

void Analyzer::update (const AnalyzerTap& tap)
{
    const auto written = tap.written();
    if (written == lastWritten || displayFreqs.empty())
        return;
    lastWritten = written;

    std::fill (fftData.begin(), fftData.end(), 0.0f);
    tap.readLatest (fftData.data(), fftSize);
    window.multiplyWithWindowingTable (fftData.data(), static_cast<size_t> (fftSize));
    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);

    // ハン窓では、振幅 A のサイン波のビンの大きさが A * N / 4 になる。0 dBFS のサイン波 (A = 1) が 0 dB
    // になるように割る
    const double norm = 4.0 / fftSize;
    for (size_t i = 0; i < displayFreqs.size(); ++i)
    {
        double sum = 0.0;
        for (int b = binLo[i]; b <= binHi[i]; ++b)
        {
            const double m = fftData[static_cast<size_t> (b)] * norm;
            sum += m * m;
        }
        const double power = sum / (binHi[i] - binLo[i] + 1);
        smoothedPower[i] = temporalKeep * smoothedPower[i] + (1.0 - temporalKeep) * power;

        const auto db = static_cast<float> (10.0 * std::log10 (smoothedPower[i] + 1.0e-20)) + tiltDb[i];
        smoothedDb[i] = juce::jmax (floorDb, db);
        peakDb[i] = juce::jmax (peakDb[i], smoothedDb[i]);
    }
}

} // namespace nagi
