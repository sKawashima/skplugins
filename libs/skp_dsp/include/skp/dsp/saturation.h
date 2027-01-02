#pragma once

#include <array>
#include <cmath>
#include <numbers>

namespace skp::dsp::saturation
{

/**
    サチュレーションの曲線と、その表示に使う計算 (Issue #35)。

    2 つの曲線を Character の割合で混ぜる:
    - Analog (トランジスタ・卓風): tanh。原点について対称なので、奇数倍音 (3 倍・5 倍…) だけが出る
    - Tube (真空管風): 正の側は tanh、負の側はゆるい tanh (tanh(k x) / k)。正と負で頭のつぶれ方が違うので、
      偶数倍音 (2 倍・4 倍…) が出る。正の側は 1 で頭打ちになり、負の側は 1 / k までゆっくり伸びる

    どちらも原点での傾きは 1 で、原点の近くは曲がらない (2 次の項が無い)。小さい音はほぼそのまま通り、
    大きい音ほど頭がつぶれて倍音が育つ (Drive 0 dB でほぼ原音。Issue #35 の決定)。
    tanh をずらして非対称にする式は原点から曲がり、小さい音にも 2 倍音が乗るので使わない。
    Tube は非対称なので直流が出る。プラグイン側で直流を取り除く
*/

/** Tube の負の側のゆるさ (k)。小さいほど負の側が遅くつぶれ、非対称が強くなって偶数倍音が増える */
inline constexpr double tubeNegativeSoftness = 0.55;

inline double analog (double x) noexcept
{
    return std::tanh (x);
}

inline double tube (double x) noexcept
{
    // 両側とも原点で値 0・傾き 1・2 次の微分 0 なので、つなぎ目はなめらか
    return x >= 0.0 ? std::tanh (x) : std::tanh (tubeNegativeSoftness * x) / tubeNegativeSoftness;
}

/** 2 つの曲線を混ぜたもの。character は 0 (Analog) – 1 (Tube) */
inline double shape (double x, double character) noexcept
{
    return (1.0 - character) * analog (x) + character * tube (x);
}

/** 1 周期を何点で計算するか (LINK の補正量と倍音の計算) */
inline constexpr int cycleSamples = 256;

/**
    LINK (自動補正) で掛けるゲイン。
    基準のサイン波 (実効値 referenceRmsDb dBFS) を、drive 倍して曲線に通したときの実効値が、
    元のサイン波と同じになるゲインを返す。直流はプラグインで取り除くので、平均を引いてから実効値を測る。
    音に応じて動かさない固定の補正 (Issue #35 の決定)
*/
inline double linkGain (double drive, double character, double referenceRmsDb = -18.0) noexcept
{
    const double rms = std::pow (10.0, referenceRmsDb / 20.0);
    const double amplitude = rms * std::numbers::sqrt2;
    std::array<double, cycleSamples> y{};
    double mean = 0.0;
    for (int i = 0; i < cycleSamples; ++i)
    {
        const double x = amplitude * std::sin (2.0 * std::numbers::pi * i / cycleSamples);
        y[static_cast<std::size_t> (i)] = shape (drive * x, character);
        mean += y[static_cast<std::size_t> (i)];
    }
    mean /= cycleSamples;
    double power = 0.0;
    for (const double v : y)
        power += (v - mean) * (v - mean);
    const double outRms = std::sqrt (power / cycleSamples);
    return outRms > 0.0 ? rms / outRms : 1.0;
}

/**
    波の頭がつぶれた量 (dB。画面の SAT)。
    ピーク peak の波を drive 倍して曲線に通したとき、曲線がまっすぐなら出るはずの振幅 (drive * peak) に対して、
    実際の振幅 (正と負の頭の平均) がどれだけ小さいか。つぶれていなければ 0 dB
*/
inline double squashDb (double peak, double drive, double character) noexcept
{
    const double in = drive * peak;
    if (in <= 0.0)
        return 0.0;
    const double out = 0.5 * (std::abs (shape (in, character)) + std::abs (shape (-in, character)));
    return out > 0.0 ? std::fmax (0.0, 20.0 * std::log10 (in / out)) : 0.0;
}

/** 倍音を何倍まで求めるか (画面の倍音バーは 2–6 倍) */
inline constexpr int maxHarmonic = 6;

/**
    振幅 peak のサイン波を drive 倍して曲線に通したときの、各倍音の大きさ (基音との差、dB)。
    result[k] が (k + 1) 倍音。result[0] (基音) は 0 dB。出ていない倍音は floorDb
*/
inline std::array<double, maxHarmonic> harmonicsDb (double peak, double drive, double character,
                                                    double floorDb = -120.0) noexcept
{
    std::array<double, cycleSamples> y{};
    for (int i = 0; i < cycleSamples; ++i)
        y[static_cast<std::size_t> (i)] = shape (drive * peak * std::sin (2.0 * std::numbers::pi * i / cycleSamples),
                                                  character);

    std::array<double, maxHarmonic> mag{};
    for (int k = 1; k <= maxHarmonic; ++k)
    {
        double re = 0.0, im = 0.0;
        for (int i = 0; i < cycleSamples; ++i)
        {
            const double a = 2.0 * std::numbers::pi * k * i / cycleSamples;
            re += y[static_cast<std::size_t> (i)] * std::cos (a);
            im += y[static_cast<std::size_t> (i)] * std::sin (a);
        }
        mag[static_cast<std::size_t> (k - 1)] = std::hypot (re, im);
    }

    std::array<double, maxHarmonic> db{};
    for (int k = 0; k < maxHarmonic; ++k)
    {
        const double ratio = mag[0] > 0.0 ? mag[static_cast<std::size_t> (k)] / mag[0] : 0.0;
        db[static_cast<std::size_t> (k)] = ratio > 0.0 ? std::fmax (floorDb, 20.0 * std::log10 (ratio)) : floorDb;
    }
    return db;
}

} // namespace skp::dsp::saturation
