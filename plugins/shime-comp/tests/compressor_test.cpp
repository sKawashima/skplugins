#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Compressor.h"
#include "LinkGain.h"
#include "TestSignals.h"

#include <algorithm>

using namespace shime;
using namespace shime::dsp;

namespace
{
constexpr double fs = test::sampleRate;

struct Settings
{
    Mode mode = Mode::twoA;
    float reduction = 60.0f;
    bool link = true;
    float outputDb = 0.0f;
};

Compressor make (const Settings& s)
{
    Compressor c;
    c.setMode (s.mode);
    c.setReduction (s.reduction);
    c.setMakeupDb (s.link ? referenceReductionDb (s.mode, s.reduction) : 0.0f);
    c.setOutputDb (s.outputDb);
    c.prepare (fs);
    return c;
}

std::vector<float> run (Compressor& c, std::vector<float> x, int block = 256)
{
    for (std::size_t i = 0; i < x.size(); i += static_cast<std::size_t> (block))
    {
        float* ch[1] = {x.data() + i};
        c.process (ch, 1, static_cast<int> (std::min<std::size_t> (static_cast<std::size_t> (block), x.size() - i)));
    }
    return x;
}

double steadyGainDb (const Settings& s, double peakDb)
{
    auto c = make (s);
    const auto x = test::sine (1000.0, peakDb, 6.0); // 遅い包絡線が落ち着くまで流す
    const auto y = run (c, x);
    const auto from = x.size() - static_cast<std::size_t> (fs / 2);
    return test::rmsDb (y, from, y.size()) - test::rmsDb (x, from, x.size());
}
} // namespace

TEST_CASE ("Link がオンなら、どのモードでも 0 VU の正弦波の音量を保つ")
{
    for (int m = 0; m < numModes; ++m)
        for (float r : {40.0f, 52.5f, 60.0f, 66.3f, 80.0f, 90.0f})
        {
            INFO ("mode " << m << " Reduction " << r);
            CHECK (steadyGainDb ({static_cast<Mode> (m), r, true, 0.0f}, referenceLevelDb) == Catch::Approx (0.0).margin (0.2));
        }
}

TEST_CASE ("Link がオフなら、沈んだ分だけ音が小さくなり、Output で上げ下げできる")
{
    const double off = steadyGainDb ({Mode::twoA, 70.0f, false, 0.0f}, referenceLevelDb);
    CHECK (off == Catch::Approx (-referenceReductionDb (Mode::twoA, 70.0f)).margin (0.2));
    CHECK (steadyGainDb ({Mode::twoA, 70.0f, false, 6.0f}, referenceLevelDb) == Catch::Approx (off + 6.0).margin (0.05));
}

TEST_CASE ("Link の持ち上げは、既定ではオンで 0 VU の沈み量と同じ")
{
    LinkGain g;
    CHECK (g.sync (true, Mode::twoA, 60.0f) == Catch::Approx (referenceReductionDb (Mode::twoA, 60.0f)));
    // 合計の上限で切らない (Output +18 と足して +18 dB を超えてよい)
    CHECK (g.sync (true, Mode::twoA, 100.0f) == Catch::Approx (referenceReductionDb (Mode::twoA, 100.0f)));
}

TEST_CASE ("Link を切り替えても持ち上げ量は変わらず、オンのあいだだけ Reduction に連動する")
{
    LinkGain g;
    const float at70 = g.sync (true, Mode::twoA, 70.0f);

    // オフにしても同じ量を残し、オフのあいだは Reduction を動かしても変わらない
    CHECK (g.sync (false, Mode::twoA, 70.0f) == Catch::Approx (at70));
    CHECK (g.sync (false, Mode::twoA, 100.0f) == Catch::Approx (at70));

    // オンに戻しても変わらず、そこから Reduction を動かした分だけ増減する
    CHECK (g.sync (true, Mode::twoA, 100.0f) == Catch::Approx (at70));
    const float moved = referenceReductionDb (Mode::twoA, 60.0f) - referenceReductionDb (Mode::twoA, 100.0f);
    CHECK (g.sync (true, Mode::twoA, 60.0f) == Catch::Approx (at70 + moved).margin (1.0e-4));
    CHECK (at70 + moved < 0.0f); // Reduction を下げると、持ち上げはマイナスにもなる
}

TEST_CASE ("保存した Link の状態を戻すと、同じ持ち上げ量になる")
{
    LinkGain a;
    a.sync (true, Mode::threeA, 80.0f);
    a.sync (false, Mode::threeA, 80.0f);
    LinkGain b;
    b.set (a.get());
    CHECK (b.sync (false, Mode::twoA, 10.0f) == Catch::Approx (a.sync (false, Mode::twoA, 10.0f)));
}

TEST_CASE ("Reduction 0 では圧縮しない")
{
    for (int m = 0; m < numModes; ++m)
        CHECK (steadyGainDb ({static_cast<Mode> (m), 0.0f, true, 0.0f}, -6.0) == Catch::Approx (0.0).margin (0.1));
}

TEST_CASE ("モードを切り替えても、音は途切れず 30 ms ほどでつながる")
{
    auto c = make ({Mode::twoA, 80.0f, true, 0.0f});
    const auto x = test::sine (100.0, -12.0, 2.0);
    auto y = run (c, {x.begin(), x.begin() + static_cast<long> (fs)});
    c.setMode (Mode::seventySixAll);
    const auto rest = run (c, {x.begin() + static_cast<long> (fs), x.end()});
    y.insert (y.end(), rest.begin(), rest.end());

    // 切り替えの前後 0.1 秒で、隣り合うサンプルの差が、切り替えの無い 100 Hz の正弦波の差の 1.5 倍を超えない
    const double maxStep = 2.0 * std::sin (std::numbers::pi * 100.0 / fs) * test::dbToGain (-12.0);
    double worst = 0.0;
    for (auto i = static_cast<std::size_t> (fs * 0.9); i < static_cast<std::size_t> (fs * 1.1); ++i)
        worst = std::max (worst, static_cast<double> (std::abs (y[i + 1] - y[i])));
    CHECK (worst < maxStep * 1.5);
}
