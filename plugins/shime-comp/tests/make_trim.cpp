// TrimData.h を作る。モードの値 (Voice.h の modeDefaults) や表を変えたら流し直して、出力で TrimData.h を置き換える
//     make_trim > ../src/core/TrimData.h
// どのモード・Reduction でも、0 VU (-18 dBFS) の 1 kHz の正弦波を入れ続けたときの出力の下がり方が
// referenceReductionDb (Link の持ち上げ量) に一致するように、閾値をずらす量を割線法で探す。
// プラグインは 2 倍のオーバーサンプリングの中で処理するので、96 kHz (48 kHz の 2 倍) で測る

#include "GainCurve.h"
#include "Voice.h"

#include <cmath>
#include <cstdio>
#include <numbers>
#include <vector>

using namespace shime::dsp;

namespace
{
constexpr double fs = 96000.0;

/** 閾値 t で、0 VU の正弦波を入れ続けたときの出力の下がり方 (dB、正の値) */
double measuredReduction (Mode m, float t)
{
    Voice v;
    v.setParams (modeDefaults (m));
    v.setCurve (curveFor (m));
    v.setThreshold (t);
    v.prepare (fs);
    const double amp = std::pow (10.0, referenceLevelDb / 20.0);
    const int n = static_cast<int> (8.0 * fs), from = n - static_cast<int> (fs / 2);
    double in = 0.0, out = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const float x = static_cast<float> (amp * std::sin (2.0 * std::numbers::pi * 1000.0 * i / fs));
        const float y = v.colour (x * v.detect (&x, 1), 0);
        if (i >= from)
        {
            in += static_cast<double> (x) * x;
            out += static_cast<double> (y) * y;
        }
    }
    return -10.0 * std::log10 (out / in);
}
} // namespace

int main()
{
    std::printf ("#pragma once\n\n"
                 "// tests/make_trim.cpp が書き出すファイル。手で書き換えない (モードの値を変えたら、作り直す)\n\n"
                 "#include <array>\n\n"
                 "namespace shime::dsp::data\n{\n"
                 "/** モードごと、Reduction 0, 1, …, 100 での閾値の補正 (dB) */\n"
                 "inline constexpr std::array<std::array<float, 101>, 4> thresholdTrim{{\n");
    for (int mi = 0; mi < numModes; ++mi)
    {
        const auto m = static_cast<Mode> (mi);
        std::printf ("    {");
        for (int k = 0; k <= 100; ++k)
        {
            const float r = static_cast<float> (k);
            const double target = referenceReductionDb (m, r);
            const float base = untrimmedThresholdFor (m, r);
            double trim = 0.0;
            // 0 VU でほとんど沈まないところは、ずれても音量に響かないので補正しない
            if (target >= 0.5)
            {
                double t0 = 0.0, e0 = measuredReduction (m, base) - target;
                double t1 = -e0, e1 = measuredReduction (m, base + static_cast<float> (t1)) - target;
                for (int it = 0; it < 6 && std::abs (e1) > 0.005 && std::abs (e1 - e0) > 1e-6; ++it)
                {
                    const double t2 = t1 - e1 * (t1 - t0) / (e1 - e0);
                    t0 = t1;
                    e0 = e1;
                    t1 = t2;
                    e1 = measuredReduction (m, base + static_cast<float> (t1)) - target;
                }
                trim = t1;
                std::fprintf (stderr, "mode %d r %.0f target %.2f trim %.3f residual %.4f\n", mi, r, target, trim, e1);
            }
            std::printf ("%s%.3ff%s", k ? (k % 10 == 0 ? ",\n     " : ", ") : "", trim, "");
        }
        std::printf ("}%s\n", mi + 1 < numModes ? "," : "");
    }
    std::printf ("}};\n} // namespace shime::dsp::data\n");
    return 0;
}
