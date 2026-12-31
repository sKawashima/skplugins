#include <catch2/catch_test_macros.hpp>

#include "Gate.h"
#include "TestSignals.h"

using namespace kowane;

namespace
{
constexpr double fs = test::sampleRate;
int samples (double seconds) { return static_cast<int> (seconds * fs); }

/** level の大きさを seconds のあいだ入れ、最後のゲインを返す */
float feed (dsp::Gate& g, float level, double seconds)
{
    float gain = g.currentGain();
    for (int i = 0; i < samples (seconds); ++i)
        gain = g.process (level);
    return gain;
}
} // namespace

TEST_CASE ("ゲートは Threshold を超えると 1 ms で開ききる")
{
    dsp::Gate g;
    g.prepare (fs);
    g.setThresholdDb (-55.0f);
    feed (g, 0.0f, 0.1);
    CHECK (g.currentGain() == 0.0f);
    CHECK (feed (g, 0.01f, 0.0011) == 1.0f); // -40 dBFS
}

TEST_CASE ("ゲートは閉じると完全に無音になる (保持 80 ms のあと 150 ms で閉じる)")
{
    dsp::Gate g;
    g.prepare (fs);
    g.setThresholdDb (-55.0f);
    feed (g, 0.01f, 0.1);
    // 検出の戻り (10 ms) と保持 (80 ms) のあいだは開いたまま
    CHECK (feed (g, 0.0f, 0.07) == 1.0f);
    // そこから 150 ms でゲイン 0 まで下がる
    const float midway = feed (g, 0.0f, 0.1);
    CHECK (midway > 0.0f);
    CHECK (midway < 1.0f);
    CHECK (feed (g, 0.0f, 0.12) == 0.0f);
}

TEST_CASE ("ゲートは Threshold と、その 6 dB 下のあいだでは開いたままにする")
{
    dsp::Gate g;
    g.prepare (fs);
    g.setThresholdDb (-40.0f);
    feed (g, 0.02f, 0.05); // -34 dBFS で開く
    // -43 dBFS は Threshold より下だが、閉じる条件 (-46 dBFS) より上
    CHECK (feed (g, 0.00708f, 1.0) == 1.0f);
    // -50 dBFS では閉じる
    CHECK (feed (g, 0.00316f, 0.5) == 0.0f);
}

TEST_CASE ("ゲートは Threshold より小さい音では開かない")
{
    dsp::Gate g;
    g.prepare (fs);
    g.setThresholdDb (-40.0f);
    CHECK (feed (g, 0.005f, 0.5) == 0.0f); // -46 dBFS
}
