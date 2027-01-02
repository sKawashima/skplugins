namespace skp::core
{

SpectrumAnalyzer::SpectrumAnalyzer (double octaves, double keep) : smoothingOctaves (octaves), temporalKeep (keep) {}

SpectrumAnalyzer::~SpectrumAnalyzer() = default;

void SpectrumAnalyzer::setDisplayFrequencies (std::vector<float> freqs, double sampleRate)
{
    // 高さだけのリサイズなどで点が変わらないときは、平均と最大値を残す
    if (bands != nullptr && freqs == displayFreqs && juce::exactlyEqual (sampleRate, bandsSampleRate))
        return;
    bandsSampleRate = sampleRate;
    displayFreqs = std::move (freqs);
    const auto n = displayFreqs.size();
    smoothedPower.assign (n, 0.0);
    smoothedDb.assign (n, floorDb);
    peakDb.assign (n, floorDb);

    const std::vector<double> centres (displayFreqs.begin(), displayFreqs.end());
    bands = std::make_unique<skp::dsp::FractionalOctaveBands> (centres, smoothingOctaves, sampleRate / fftSize,
                                                               fftSize / 2);
}

void SpectrumAnalyzer::resetPeak()
{
    std::fill (peakDb.begin(), peakDb.end(), floorDb);
}

void SpectrumAnalyzer::setPeakHold (bool shouldHold)
{
    if (holdPeaks && !shouldHold)
        resetPeak();
    holdPeaks = shouldHold;
}

void SpectrumAnalyzer::analyse (const float* latest)
{
    if (!ready())
        return;

    std::fill (fftData.begin(), fftData.end(), 0.0f);
    std::copy (latest, latest + fftSize, fftData.begin());
    window.multiplyWithWindowingTable (fftData.data(), static_cast<size_t> (fftSize));
    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);

    // ハン窓では、振幅 A のサイン波のビンの大きさが A * N / 4 になる。0 dBFS のサイン波 (A = 1) が 0 dB
    // になるように割る
    const float norm = 4.0f / fftSize;
    for (size_t k = 0; k < binPower.size(); ++k)
    {
        const float m = fftData[k] * norm;
        binPower[k] = m * m;
    }

    for (size_t i = 0; i < displayFreqs.size(); ++i)
    {
        const double power = bands->bandPower (i, binPower.data());
        smoothedPower[i] = temporalKeep * smoothedPower[i] + (1.0 - temporalKeep) * power;

        const auto db = static_cast<float> (10.0 * std::log10 (smoothedPower[i] + 1.0e-20));
        smoothedDb[i] = juce::jmax (floorDb, db);
        peakDb[i] = holdPeaks ? juce::jmax (peakDb[i], smoothedDb[i]) : floorDb;
    }
}

} // namespace skp::core
