#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "TestSignals.h"
#include "Voice.h"

#include <algorithm>

using namespace shime;
using namespace shime::dsp;

namespace
{
constexpr double fs = test::sampleRate;

Voice makeVoice (Mode m, float thresholdDb)
{
    Voice v;
    v.setCurve (curveFor (m));
    v.setParams (modeDefaults (m));
    v.prepare (fs);
    v.setThreshold (thresholdDb);
    return v;
}

/** 正弦波を通し、最後の 0.5 秒の、入力に対する出力の大きさ (dB) */
double steadyGainDb (Voice& v, double peakDb, double seconds = 8.0) // 遅い包絡線が落ち着くまで流す
{
    const auto x = test::sine (1000.0, peakDb, seconds);
    std::vector<float> y (x.size());
    for (std::size_t i = 0; i < x.size(); ++i)
        y[i] = x[i] * v.detect (&x[i], 1);
    const auto from = x.size() - static_cast<std::size_t> (fs / 2);
    return test::rmsDb (y, from, y.size()) - test::rmsDb (x, from, x.size());
}

/** -6 dBFS の正弦波を burst 秒入れてから -40 dBFS に落とし、落としてから at 秒後の沈み量 */
double reductionAfter (Mode m, double burst, double at)
{
    auto v = makeVoice (m, -24.0f);
    for (const float s : test::sine (1000.0, -6.0, burst))
        v.detect (&s, 1);
    for (const float s : test::sine (1000.0, -40.0, at))
        v.detect (&s, 1);
    return v.reductionDb();
}
} // namespace

TEST_CASE ("どのモードも、1 kHz の正弦波をおおむね表 (CLA で測った値) のとおりに沈める")
{
    // Voice だけでは、フィードバック型の検出 (沈めたあとの音を見る) のために表から最大 1 dB ほどずれる。
    // 0 VU でのずれは TrimData.h の閾値の補正で打ち消す (compressor_test の Link のテストで、0.2 dB 以内を確かめる)
    for (int m = 0; m < numModes; ++m)
        for (double level : {-30.0, -18.0, -6.0})
        {
            const auto mode = static_cast<Mode> (m);
            auto v = makeVoice (mode, -24.0f);
            INFO ("mode " << m << " level " << level);
            CHECK (-steadyGainDb (v, level) == Catch::Approx (curveFor (mode).reductionDb (static_cast<float> (level) + 24.0f)).margin (1.2));
        }
}

TEST_CASE ("光学式 (2A / 3A) は、長く圧縮したあとほどゆっくり戻る")
{
    for (auto m : {Mode::twoA, Mode::threeA})
    {
        INFO ("mode " << static_cast<int> (m));
        CHECK (reductionAfter (m, 4.0, 0.5) > reductionAfter (m, 0.1, 0.5) + 0.3);
    }
}

TEST_CASE ("76 は光学式より速くかかる")
{
    auto attackGr = [] (Mode m)
    {
        auto v = makeVoice (m, -24.0f);
        for (const float s : test::sine (1000.0, -6.0, 0.002))
            v.detect (&s, 1);
        return v.reductionDb();
    };
    // 76 All と 3A は比べない。CLA-76 の All は最初の 2 ms ほどほとんどかからず、CLA-3A は 1 ms から沈み始める
    CHECK (attackGr (Mode::seventySix) > attackGr (Mode::twoA) + 3.0);
}

TEST_CASE ("左右の大きい方で検出し、同じゲインを両方にかける")
{
    auto v = makeVoice (Mode::twoA, -30.0f);
    const auto loud = test::sine (1000.0, -6.0, 1.0);
    float g = 1.0f;
    for (const float s : loud)
    {
        const float x[2] = {s, 0.0f};
        g = v.detect (x, 2);
    }
    const double grLeftOnly = v.reductionDb();
    v.reset();
    for (const float s : loud)
    {
        const float x[2] = {0.0f, s};
        g = v.detect (x, 2);
    }
    CHECK (v.reductionDb() == Catch::Approx (grLeftOnly).margin (0.01));
    CHECK (g < 0.5f);
}
