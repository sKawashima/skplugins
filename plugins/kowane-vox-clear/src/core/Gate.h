#pragma once

#include <algorithm>
#include <cmath>

namespace kowane::dsp
{

/**
    ノイズゲート (Issue #20)。Threshold を超えると開き、閉じたときは完全に無音にする。

    開き閉めは固定:
      - 開く: 1 ms (直線でゲイン 0 → 1)
      - 保持: 80 ms (レベルが閉じる条件を満たしても、すぐには閉じない)
      - 閉じる: 150 ms (直線でゲイン 1 → 0)
      - 閉じる条件は Threshold より 6 dB 下 (境目でバタバタ開き閉めしないため)

    ステレオでは、左右の大きい方の絶対値を detector に渡し、返ったゲインを両方にかける
*/
class Gate
{
public:
    static constexpr double openSeconds = 0.001;
    static constexpr double holdSeconds = 0.080;
    static constexpr double closeSeconds = 0.150;
    static constexpr float hysteresisDb = 6.0f;
    /** レベル検出の戻りの時定数。波の谷でゲートが閉じかけないよう、ピークをなだらかにつなぐ */
    static constexpr double detectorReleaseSeconds = 0.010;

    void prepare (double sampleRate) noexcept
    {
        openStep = static_cast<float> (1.0 / (openSeconds * sampleRate));
        closeStep = static_cast<float> (1.0 / (closeSeconds * sampleRate));
        holdSamples = static_cast<int> (holdSeconds * sampleRate);
        detectorRelease = static_cast<float> (std::exp (-1.0 / (detectorReleaseSeconds * sampleRate)));
        reset();
    }

    void setThresholdDb (float db) noexcept
    {
        openLevel = std::pow (10.0f, db * 0.05f);
        closeLevel = std::pow (10.0f, (db - hysteresisDb) * 0.05f);
    }

    /** detector は左右の大きい方の絶対値。かけるゲイン (0..1) を返す */
    float process (float detector) noexcept
    {
        envelope = std::max (detector, envelope * detectorRelease);

        if (envelope >= openLevel)
        {
            open = true;
            holdLeft = holdSamples;
        }
        else if (open && envelope < closeLevel)
        {
            if (holdLeft > 0)
                --holdLeft;
            else
                open = false;
        }
        else if (open)
        {
            // Threshold と閉じる条件のあいだでは開いたままにし、保持の時間を数え直す
            holdLeft = holdSamples;
        }

        gain = open ? std::min (1.0f, gain + openStep) : std::max (0.0f, gain - closeStep);
        return gain;
    }

    float currentGain() const noexcept { return gain; }
    bool isOpen() const noexcept { return open; }

    void reset() noexcept
    {
        envelope = 0.0f;
        gain = 0.0f;
        open = false;
        holdLeft = 0;
    }

private:
    float openStep = 0.0f, closeStep = 0.0f, detectorRelease = 0.0f;
    int holdSamples = 0, holdLeft = 0;
    float openLevel = 0.0f, closeLevel = 0.0f;
    float envelope = 0.0f, gain = 0.0f;
    bool open = false;
};

} // namespace kowane::dsp
