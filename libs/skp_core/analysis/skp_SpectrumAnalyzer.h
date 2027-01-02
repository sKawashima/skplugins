#pragma once

#include <skp/dsp/band_power.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace skp::core
{

/**
    ピンクノイズが水平に見えるスペクトルの計算 (UI スレッドで動かす)。NAGI EQ (Issue #4) から移した。

    直近の信号を FFT し、表示する点ごとに、その点を中心とする分数オクターブ帯域のパワーを求める
    (skp::dsp::FractionalOctaveBands)。ピンクノイズはオクターブあたりのエネルギーが一定なので、
    帯域のパワーは周波数によらず同じになり、水平に見える (FFT のビンごとに見たときの -3 dB/oct を、
    帯域幅が周波数に比例する分の +3 dB/oct が打ち消す)。
    値は dBFS で返す。帯域に収まる 0 dBFS のサイン波は 0 dB になる。帯域が FFT のビンより狭い低域
    (48 kHz で約 200 Hz 以下) では、ピンクノイズが水平になるのを優先するので、サイン波は低めに出る
*/
class SpectrumAnalyzer
{
public:
    static constexpr int fftOrder = 13;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr float floorDb = -120.0f;

    /**
        @param smoothingOctaves  平均を取る幅 (オクターブ)。広いほど線は落ち着くが、細い山は台形に潰れる
        @param temporalKeep      1 回ごとに前の値を残す割合 (パワーの指数平均)。大きいほど揺れが落ち着く
    */
    explicit SpectrumAnalyzer (double smoothingOctaves = 1.0 / 24.0, double temporalKeep = 0.85);
    ~SpectrumAnalyzer();

    /** 表示する点の周波数を決める。点の数か範囲が変わったときに呼ぶ */
    void setDisplayFrequencies (std::vector<float> freqs, double sampleRate);

    /** tap の stream 本目から直近の信号を読み、表示する値を更新する。新しい信号が無ければ何もしない */
    template <typename Tap>
    void update (const Tap& tap, int stream = 0)
    {
        const auto w = tap.written();
        if (w == lastWritten || !ready())
            return;
        lastWritten = w;
        tap.readAt (w, stream, input.data(), fftSize);
        analyse (input.data());
    }

    /** 直近の fftSize 個の信号 (古い順) から、表示する値を更新する */
    void analyse (const float* latest);

    /** 最大値を残す値を消す */
    void resetPeak();

    /** 最大値を残すかどうか。オフにすると、残した値を消し、オフのあいだは残さない */
    void setPeakHold (bool shouldHold);

    const std::vector<float>& levels() const noexcept { return smoothedDb; }
    const std::vector<float>& peaks() const noexcept { return peakDb; }

private:
    bool ready() const noexcept { return bands != nullptr && !displayFreqs.empty(); }

    const double smoothingOctaves, temporalKeep;
    juce::dsp::FFT fft{fftOrder};
    juce::dsp::WindowingFunction<float> window{static_cast<size_t> (fftSize), juce::dsp::WindowingFunction<float>::hann,
                                               false};
    std::vector<float> input = std::vector<float> (fftSize, 0.0f);
    std::vector<float> fftData = std::vector<float> (2 * fftSize, 0.0f);

    std::vector<float> displayFreqs;
    std::unique_ptr<skp::dsp::FractionalOctaveBands> bands;
    /** ビンごとのパワー (0 dBFS のサイン波が中心のビンで 1) */
    std::vector<float> binPower = std::vector<float> (fftSize / 2 + 1, 0.0f);
    bool holdPeaks = true;
    double bandsSampleRate = 0.0;
    std::vector<double> smoothedPower;
    std::vector<float> smoothedDb, peakDb;
    std::uint32_t lastWritten = 0;
};

} // namespace skp::core
