#include <catch2/catch_test_macros.hpp>

#include "OptoComp.h"
#include "TestSignals.h"

#include <algorithm>
#include <cmath>

using namespace kowane;

namespace
{
constexpr double fs = test::sampleRate;

/** 1 kHz の正弦波を RMS で rmsDb の大きさにしたときのピーク */
double peakForRms (double rmsDb) { return std::pow (10.0, rmsDb / 20.0) * std::sqrt (2.0); }

/** 1 サンプルずつ通し、出力 (持ち上げたあと) を返す */
std::vector<float> run (dsp::OptoComp& c, const std::vector<float>& x)
{
    std::vector<float> y (x.size());
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const float pre = x[i] * c.gain();
        c.update (std::abs (pre));
        y[i] = pre * c.makeupGain();
    }
    return y;
}

/** 正弦波を seconds 入れたあとの沈み量 (最後の 0.1 秒の平均) */
double steadyReduction (float peakReduction, double rmsDb, double seconds = 2.0)
{
    dsp::OptoComp c;
    c.prepare (fs);
    c.setPeakReduction (peakReduction);
    const auto x = test::sine (1000.0, peakForRms (rmsDb), seconds);
    double sum = 0.0;
    int n = 0;
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const float pre = x[i] * c.gain();
        c.update (std::abs (pre));
        if (i + static_cast<std::size_t> (fs / 10) >= x.size())
        {
            sum += c.reductionDb();
            ++n;
        }
    }
    return sum / n;
}

/** -6 dBFS の正弦波を burstSeconds 入れてから無音にし、無音にしてから at 秒後の沈み量を返す (先頭は無音にした瞬間) */
std::vector<double> releaseCurve (double burstSeconds, std::initializer_list<double> at)
{
    dsp::OptoComp c;
    c.prepare (fs);
    c.setPeakReduction (60.0f);
    run (c, test::sine (1000.0, peakForRms (-6.0), burstSeconds));
    std::vector<double> out{c.reductionDb()};
    double t = 0.0;
    for (double target : at)
    {
        while (t < target)
        {
            c.update (0.0f);
            t += 1.0 / fs;
        }
        out.push_back (c.reductionDb());
    }
    return out;
}
} // namespace

TEST_CASE ("コンプは初期の Peak Reduction で、-18 dBFS の歌を 1–2 dB 沈める")
{
    const double gr = steadyReduction (dsp::OptoComp::defaultPeakReduction, -18.0);
    CHECK (gr > 1.0);
    CHECK (gr < 2.0);
}

TEST_CASE ("コンプは Peak Reduction 0 では沈めず、上げるほど深く沈める")
{
    CHECK (steadyReduction (0.0f, -6.0) == 0.0);
    double prev = 0.0;
    for (float p : {10.0f, 25.0f, 50.0f, 75.0f, 100.0f})
    {
        const double gr = steadyReduction (p, -18.0);
        INFO ("Peak Reduction " << p);
        CHECK (gr > prev);
        prev = gr;
    }
}

TEST_CASE ("コンプは入力が大きいほど深く沈めるが、比はなだらか (12 dB 上げても沈みは 12 dB 増えない)")
{
    const double low = steadyReduction (60.0f, -18.0);
    const double high = steadyReduction (60.0f, -6.0);
    CHECK (high > low + 2.0);
    CHECK (high < low + 9.0);
}

TEST_CASE ("コンプのリリースは 2 段: 約 0.06 秒で半分戻り、残りはゆっくり戻る")
{
    const auto r = releaseCurve (1.0, {0.06, 0.3, 6.0});
    REQUIRE (r[0] > 6.0);
    CHECK (r[1] < r[0] * 0.6);
    CHECK (r[1] > r[0] * 0.3);
    CHECK (r[2] > r[0] * 0.15); // 0.3 秒ではまだ戻りきらない
    CHECK (r[3] < 0.2);          // 数秒で戻りきる
}

TEST_CASE ("コンプは長く圧縮したあとほど、ゆっくり戻る (光学素子の記憶)")
{
    const auto shortBurst = releaseCurve (0.3, {1.0});
    const auto longBurst = releaseCurve (5.0, {1.0});
    CHECK (longBurst[1] > shortBurst[1] + 0.5);
}

TEST_CASE ("AUTO GAIN は、沈んだ分を持ち上げて、入力とほぼ同じ音量に戻す")
{
    const auto x = test::sine (1000.0, peakForRms (-12.0), 20.0);
    const auto from = x.size() - static_cast<std::size_t> (fs);

    dsp::OptoComp on;
    on.prepare (fs);
    on.setPeakReduction (60.0f);
    const auto yOn = run (on, x);
    CHECK (std::abs (test::rmsDb (yOn, from, x.size()) - test::rmsDb (x, from, x.size())) < 0.5);

    dsp::OptoComp off;
    off.prepare (fs);
    off.setPeakReduction (60.0f);
    off.setAutoGain (false);
    const auto yOff = run (off, x);
    CHECK (test::rmsDb (yOff, from, x.size()) < test::rmsDb (x, from, x.size()) - 3.0);
}

TEST_CASE ("AUTO GAIN を切り替えても、持ち上げ量は一度に跳ねず、20 ms ほどで移る")
{
    dsp::OptoComp c;
    c.prepare (fs);
    c.setPeakReduction (60.0f);
    c.setAutoGain (false);
    const float x = static_cast<float> (peakForRms (-9.0));
    // 長く沈めて、持ち上げ量の平均 (makeupDb) を十分に溜める
    for (int i = 0; i < static_cast<int> (fs * 10); ++i)
        c.update (std::abs (x * c.gain()));
    REQUIRE (c.reductionDb() > 4.0f);
    REQUIRE (c.makeupGain() == 1.0f);

    c.setAutoGain (true);
    float prev = c.makeupGain();
    float maxStepDb = 0.0f;
    for (int i = 0; i < static_cast<int> (fs * 0.2); ++i)
    {
        c.update (std::abs (x * c.gain()));
        const float g = c.makeupGain();
        maxStepDb = std::max (maxStepDb, 20.0f * std::log10 (g / prev));
        prev = g;
    }
    // 1 サンプルの変化は 0.01 dB 未満 (クリックにならない) で、0.2 秒後には沈み量の近くまで持ち上がっている
    CHECK (maxStepDb < 0.01f);
    CHECK (20.0f * std::log10 (c.makeupGain()) > c.reductionDb() - 1.5f);
}
