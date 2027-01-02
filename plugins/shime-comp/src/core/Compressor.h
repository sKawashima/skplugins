#pragma once

#include "GainCurve.h"
#include "Transformer.h"
#include "Voice.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace shime::dsp
{

/**
    SHIME Comp の音の処理の全体 (Issue #36)。オーバーサンプリングしたあとのサンプルレートで動かす。

        入力 → 4 つのモードの圧縮と音色 (選んだモードだけを鳴らし、切り替えは 30 ms でつなぐ)
             → Link の持ち上げ → トランス (オプション) → Output

    4 つのモードは常に入力で状態を進め、音色のフィルターも回しておく。切り替えた瞬間に、
    前の音から途切れずにつながる。Link の持ち上げ量は外 (LinkGain) で決めて、setMakeupDb で渡す
*/
class Compressor
{
public:
    static constexpr double modeSwitchSeconds = 0.03;
    static constexpr double parameterSmoothingSeconds = 0.02;
    Compressor()
    {
        for (int m = 0; m < numModes; ++m)
        {
            voices[static_cast<size_t> (m)].setCurve (curveFor (static_cast<Mode> (m)));
            voices[static_cast<size_t> (m)].setParams (modeDefaults (static_cast<Mode> (m)));
        }
    }

    /** 調整用 (シミュレーター)。prepare の前に呼ぶ */
    void setVoiceParams (Mode m, const VoiceParams& p) noexcept { voices[static_cast<size_t> (m)].setParams (p); }
    const VoiceParams& getVoiceParams (Mode m) const noexcept { return voices[static_cast<size_t> (m)].getParams(); }

    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        for (auto& v : voices)
            v.prepare (fs);
        transformer.prepare (fs);
        switchCoef = smoothingCoefficient (modeSwitchSeconds, fs);
        smoothCoef = smoothingCoefficient (parameterSmoothingSeconds, fs);
        reset();
    }

    /** 状態を消し、パラメータの値へ一度に移す */
    void reset() noexcept
    {
        transformer.reset();
        for (int m = 0; m < numModes; ++m)
        {
            const auto i = static_cast<size_t> (m);
            weight[i] = m == static_cast<int> (mode) ? 1.0f : 0.0f;
            thresholdDb[i] = thresholdFor (static_cast<Mode> (m), reduction);
            voices[i].setThreshold (thresholdDb[i]);
            voices[i].reset();
        }
        makeupDb = targetMakeupDb();
        outputDb = targetOutputDb;
        grDb = 0.0f;
    }

    void setMode (Mode m) noexcept { mode = m; }
    void setReduction (float r) noexcept { reduction = std::clamp (r, 0.0f, 100.0f); }
    /** Link の持ち上げ量 (dB)。LinkGain::sync の値 */
    void setMakeupDb (float db) noexcept { targetMakeup = db; }
    void setOutputDb (float db) noexcept { targetOutputDb = db; }
    void setTransformer (bool on) noexcept { transformer.setEnabled (on); }

    Mode getMode() const noexcept { return mode; }

    /** 今の沈み量 (dB、0 以上)。鳴らしているモードの重みで混ぜた値 */
    float reductionDb() const noexcept { return grDb; }

    /** n サンプルを、channels 本 (1 か 2) のその場で処理する */
    void process (float* const* ch, int channels, int n) noexcept
    {
        channels = std::clamp (channels, 1, 2);

        // 閾値の目標は、ブロックごとに 1 回だけ求める (表を二分法で引くので)
        std::array<float, numModes> targetThreshold{};
        for (int m = 0; m < numModes; ++m)
            targetThreshold[static_cast<size_t> (m)] = thresholdFor (static_cast<Mode> (m), reduction);
        const float makeupTarget = targetMakeupDb();

        for (int i = 0; i < n; ++i)
        {
            std::array<float, 2> x{ch[0][i], channels > 1 ? ch[1][i] : 0.0f};
            std::array<float, 2> y{};
            float gr = 0.0f;
            for (int m = 0; m < numModes; ++m)
            {
                const auto mi = static_cast<size_t> (m);
                auto& v = voices[mi];
                weight[mi] += ((m == static_cast<int> (mode) ? 1.0f : 0.0f) - weight[mi]) * switchCoef;
                thresholdDb[mi] += (targetThreshold[mi] - thresholdDb[mi]) * smoothCoef;
                v.setThreshold (thresholdDb[mi]);
                const float g = v.detect (x.data(), channels);
                for (int c = 0; c < channels; ++c)
                    y[static_cast<size_t> (c)] += weight[mi] * v.colour (x[static_cast<size_t> (c)] * g, c);
                gr += weight[mi] * v.reductionDb();
            }
            grDb = gr;

            makeupDb += (makeupTarget - makeupDb) * smoothCoef;
            outputDb += (targetOutputDb - outputDb) * smoothCoef;
            const float makeup = std::pow (10.0f, makeupDb * 0.05f);
            const float out = std::pow (10.0f, outputDb * 0.05f);
            const bool useTransformer = ! transformer.isSilent();
            for (int c = 0; c < channels; ++c)
            {
                float s = y[static_cast<size_t> (c)] * makeup;
                if (useTransformer)
                    s = transformer.process (s, c);
                ch[c][i] = s * out;
            }
            transformer.advance();
        }
    }

private:
    float targetMakeupDb() const noexcept { return targetMakeup; }

    std::array<Voice, numModes> voices{};
    Transformer transformer;
    double fs = 48000.0;
    Mode mode = Mode::twoA;
    float reduction = 40.0f;
    float targetMakeup = 0.0f, targetOutputDb = 0.0f;

    float switchCoef = 0.0f, smoothCoef = 0.0f;
    std::array<float, numModes> weight{}, thresholdDb{};
    float makeupDb = 0.0f, outputDb = 0.0f, grDb = 0.0f;
};

} // namespace shime::dsp
