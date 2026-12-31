#include <catch2/catch_test_macros.hpp>

#include "HighPass.h"
#include "TestSignals.h"

using namespace kowane;

namespace
{
double gainDbAt (double hz, double cutoff, double fs = test::sampleRate)
{
    dsp::HighPass48 hp;
    hp.prepare (fs);
    hp.setCutoff (cutoff);
    auto x = test::sine (hz, 0.5, 2.0, fs);
    auto y = x;
    for (auto& s : y)
        s = hp.process (s);
    // 立ち上がりの過渡を捨てて、後ろ半分で比べる
    const auto from = y.size() / 2;
    return test::rmsDb (y, from, y.size()) - test::rmsDb (x, from, x.size());
}
} // namespace

TEST_CASE ("ハイパスはカットの周波数で -3 dB になる (バターワース)")
{
    CHECK (std::abs (gainDbAt (80.0, 80.0) + 3.01) < 0.3);
}

TEST_CASE ("ハイパスは 48 dB/oct で、1 オクターブ下を約 -48 dB まで消す")
{
    // 8 次のバターワースは、1 オクターブ下で 10 log10(1 + 2^16) ≈ 48.2 dB 下がる
    CHECK (std::abs (gainDbAt (40.0, 80.0) + 48.2) < 1.0);
    CHECK (gainDbAt (20.0, 80.0) < -90.0);
}

TEST_CASE ("ハイパスはカットより上の声の帯域をほぼそのまま通す")
{
    CHECK (std::abs (gainDbAt (300.0, 80.0)) < 0.1);
    CHECK (std::abs (gainDbAt (3000.0, 80.0)) < 0.05);
}

TEST_CASE ("ハイパスはサンプルレートが変わっても同じ周波数で切る")
{
    CHECK (std::abs (gainDbAt (80.0, 80.0, 96000.0) + 3.01) < 0.3);
    CHECK (std::abs (gainDbAt (40.0, 80.0, 44100.0) + 48.2) < 1.0);
}
