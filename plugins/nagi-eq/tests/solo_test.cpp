#include <catch2/catch_test_macros.hpp>

#include "Solo.h"

#include <cmath>

using namespace nagi::core;
using skp::dsp::BandSettings;
using skp::dsp::BandType;

namespace
{
constexpr double fs = 48000.0;

double soloDb (const BandSettings& s, double hz)
{
    return soloMagnitudeDb (designSolo (s, fs), hz, fs);
}

bool near (double a, double b, double tol)
{
    return std::abs (a - b) < tol;
}
} // namespace

TEST_CASE ("ベルのソロは、中心で 0 dB のバンドパスにバンドのゲインを掛ける")
{
    const BandSettings bell{BandType::bell, 2000.0, 6.0, 1.2, 2};
    CHECK (near (soloDb (bell, 2000.0), 6.0, 0.05));
    // 中心から離れた帯域は抜かない
    CHECK (soloDb (bell, 200.0) < -12.0);
    CHECK (soloDb (bell, 15000.0) < -12.0);

    const BandSettings cut{BandType::bell, 2000.0, -12.0, 1.2, 2};
    CHECK (near (soloDb (cut, 2000.0), -12.0, 0.05));
}

TEST_CASE ("ベルのソロの帯域の端は、バンドパスの -3 dB の点")
{
    const BandSettings bell{BandType::bell, 1000.0, 0.0, 0.8, 2};
    const auto r = soloRange (bell, 10.0, 20000.0, fs);
    CHECK (r.low < 1000.0);
    CHECK (r.high > 1000.0);
    CHECK (near (soloDb (bell, r.low), -3.01, 0.1));
    CHECK (near (soloDb (bell, r.high), -3.01, 0.1));

    // 高域では双一次変換でアナログの式より狭くなる。掛ける係数の -3 dB の点を返す
    const BandSettings high{BandType::bell, 12000.0, 0.0, 1.0, 2};
    const auto h = soloRange (high, 10.0, 20000.0, fs);
    CHECK (near (soloDb (high, h.low), -3.01, 0.05));
    CHECK (near (soloDb (high, h.high), -3.01, 0.05));
    CHECK (h.high < 16000.0);
}

TEST_CASE ("HP のソロは、削られる側 (周波数より下) を元の大きさで、同じ段の数で抜く")
{
    // Q を上げて山を付けても、ソロの側は山の無いバターワースで抜く
    const BandSettings hp{BandType::highPass, 200.0, 0.0, 2.0, 2};
    CHECK (near (soloDb (hp, 20.0), 0.0, 0.05));
    CHECK (near (soloDb (hp, 200.0), -3.01, 0.1));
    // 24 dB/oct (2 段) なので、1 オクターブ上でおよそ -24 dB
    CHECK (near (soloDb (hp, 400.0), -24.1, 1.0));
    // ゲインの値は使わない
    const BandSettings hpGain{BandType::highPass, 200.0, -20.0, 0.707, 2};
    CHECK (near (soloDb (hpGain, 20.0), 0.0, 0.05));

    const auto r = soloRange (hp, 10.0, 20000.0, fs);
    CHECK (r.low == 10.0);
    CHECK (r.high == 200.0);
}

TEST_CASE ("LP のソロは、削られる側 (周波数より上) を抜く")
{
    const BandSettings lp{BandType::lowPass, 5000.0, 0.0, 0.707, 4};
    CHECK (near (soloDb (lp, 15000.0), 0.0, 0.2));
    CHECK (soloDb (lp, 1000.0) < -40.0);
    const auto r = soloRange (lp, 10.0, 20000.0, fs);
    CHECK (r.low == 5000.0);
    CHECK (r.high == 20000.0);
}

TEST_CASE ("シェルフのソロは、効いている側をバンドのゲインを掛けて抜く")
{
    const BandSettings ls{BandType::lowShelf, 300.0, 4.0, 0.7, 2};
    CHECK (near (soloDb (ls, 30.0), 4.0, 0.05));
    CHECK (soloDb (ls, 3000.0) < -30.0);
    CHECK (soloRange (ls, 10.0, 20000.0, fs).high == 300.0);

    const BandSettings hs{BandType::highShelf, 6000.0, -3.0, 0.7, 2};
    CHECK (near (soloDb (hs, 18000.0), -3.0, 0.3));
    CHECK (soloDb (hs, 600.0) < -30.0);
    CHECK (soloRange (hs, 10.0, 20000.0, fs).low == 6000.0);
}

TEST_CASE ("段の組み方が変わるのは、種類か、HP / LP の段の数が変わったとき")
{
    const BandSettings a{BandType::bell, 1000.0, 0.0, 1.0, 2};
    auto b = a;
    b.sections = 4;
    CHECK_FALSE (soloStructureDiffers (a, b));
    b.type = BandType::highShelf;
    CHECK (soloStructureDiffers (a, b));

    const BandSettings hp{BandType::highPass, 100.0, 0.0, 0.707, 1};
    auto hp2 = hp;
    hp2.sections = 3;
    CHECK (soloStructureDiffers (hp, hp2));
}
