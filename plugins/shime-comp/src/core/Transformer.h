#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace shime::dsp
{

/**
    出力トランスの色 (Issue #36 で決めたもの)。どのモードにも共通で、圧縮のあとにだけかける。
    ほとんど歪んで聞こえない程度に薄くする。

    トランスの鉄心の磁束は電圧の積分なので、低い周波数ほど大きくなり、低域だけが飽和に近づく。
    これを、入力を 1 次のローパス (角 cornerHz) に通した値 e で表し、e にだけ次の非線形をかける:
      - 飽和 (主に 3 次の倍音): -cubic · e³。大きい低域ほど増える
      - ヒステリシス (小さい音でも残る奇数次の倍音): hysteresis · (ε tanh(e/ε) - e)。
        e が ε より十分大きいと、大きさに対する割合は音が小さいほど大きい (鉄心の保磁力で、小さい音ほど歪みの割合が上がる)
      - 非対称 (2 次の倍音): asymmetry · e² から直流を除いたもの。巻線に流れる直流で、飽和が正負で偏る
    帯域の端の減衰と、高域の共振は入れない (Issue #36)。
    足すのは倍音だけで、小さい音での基本波の大きさは変わらない (オン・オフで音量がそろう)
*/
class Transformer
{
public:
    static constexpr double cornerHz = 40.0;
    static constexpr float cubic = 0.12f;
    static constexpr float hysteresis = 0.008f;
    static constexpr float hysteresisWidth = 0.003f; // ε (-50 dBFS)
    static constexpr float asymmetry = 0.006f;
    /** オン / オフを切り替えるときに移す時間 */
    static constexpr double switchSeconds = 0.02;

    void prepare (double sampleRate) noexcept
    {
        lpCoef = static_cast<float> (1.0 - std::exp (-2.0 * std::numbers::pi * cornerHz / sampleRate));
        dcCoef = static_cast<float> (1.0 - std::exp (-2.0 * std::numbers::pi * 5.0 / sampleRate));
        switchCoef = static_cast<float> (1.0 - std::exp (-1.0 / (switchSeconds * sampleRate)));
        reset();
        amount = target;
    }

    void reset() noexcept
    {
        flux = {};
        dc = {};
    }

    void setEnabled (bool on) noexcept { target = on ? 1.0f : 0.0f; }

    /** オフで切り替えも終わっていれば、何もしない */
    bool isSilent() const noexcept { return target == 0.0f && amount < 1.0e-4f; }

    /** 1 サンプル進めて、チャンネル channel の値を返す。すべてのチャンネルを同じ順に呼んだあと advance() を呼ぶ */
    float process (float x, int channel) noexcept
    {
        const auto c = static_cast<size_t> (channel);
        flux[c] += (x - flux[c]) * lpCoef;
        // 非線形の項に入れる磁束は、0 dBFS を超えたあたりから滑らかに頭打ちにする (fluxLimit を超えない)。
        // Link で大きく持ち上げたあと (0 dBFS を大きく超える) でも、e³ が折り返して発散しないようにする。
        // 角のある頭打ちだと高次の倍音が出るので、e / (1 + |e / L|^6)^(1/6) の滑らかな形にする (-6 dBFS では 0.1% も変わらない)
        const float e = softLimit (flux[c]);
        const float sq = e * e;
        dc[c] += (sq - dc[c]) * dcCoef;
        const float added = -cubic * e * sq
                            + hysteresis * (hysteresisWidth * std::tanh (e / hysteresisWidth) - e)
                            + asymmetry * (sq - dc[c]);
        return x + amount * added;
    }

    static constexpr float fluxLimit = 1.0f;

    static float softLimit (float e) noexcept
    {
        const float r = e / fluxLimit;
        const float r2 = r * r;
        return e / std::cbrt (std::sqrt (1.0f + r2 * r2 * r2));
    }

    void advance() noexcept { amount += (target - amount) * switchCoef; }

private:
    float lpCoef = 0.0f, dcCoef = 0.0f, switchCoef = 0.0f;
    float target = 0.0f, amount = 0.0f;
    std::array<float, 2> flux{}, dc{};
};

} // namespace shime::dsp
