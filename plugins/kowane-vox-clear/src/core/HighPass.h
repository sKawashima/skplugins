#pragma once

#include "Svf.h"

#include <array>

namespace kowane::dsp
{

/**
    48 dB/oct のハイパス (8 次のバターワース。Issue #20)。カットより下をほぼすべて消す。
    2 次の状態変数フィルターを 4 段重ねる。周波数を動かしても音が切れないよう、
    周波数は毎サンプル変えられる (tan を 1 回だけ計算し、4 段で使い回す)
*/
class HighPass48
{
public:
    static constexpr int numSections = 4;

    /** 8 次のバターワースを 2 次 4 段に分けたときの各段の Q (1 / (2 cos((2i - 1) pi / 16))) */
    static constexpr std::array<double, numSections> sectionQ{0.50979557910415917, 0.60134488693504529,
                                                              0.89997622313641570, 2.56291544774150616};

    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        reset();
    }

    void setCutoff (double hz) noexcept
    {
        const float g = Svf::prewarp (hz, fs);
        for (int i = 0; i < numSections; ++i)
            sections[static_cast<std::size_t> (i)].setCoefficients (g, static_cast<float> (1.0 / sectionQ[static_cast<std::size_t> (i)]));
    }

    float process (float x) noexcept
    {
        for (auto& s : sections)
            x = s.highpass (x);
        return x;
    }

    void reset() noexcept
    {
        for (auto& s : sections)
            s.reset();
    }

private:
    double fs = 48000.0;
    std::array<Svf, numSections> sections{};
};

} // namespace kowane::dsp
