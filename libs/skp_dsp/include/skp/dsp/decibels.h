#pragma once

#include <cmath>

namespace skp::dsp
{

/** これ以下の dB は無音 (ゲイン 0) として扱う */
inline constexpr float minusInfinityDb = -100.0f;

/** dB をリニアのゲインに変える。minusInfinityDb 以下は 0 を返す */
inline float dbToGain (float db) noexcept
{
    return db > minusInfinityDb ? std::pow (10.0f, db * 0.05f) : 0.0f;
}

/** リニアのゲインを dB に変える。0 以下は minusInfinityDb を返す */
inline float gainToDb (float gain) noexcept
{
    return gain > 0.0f ? std::fmax (minusInfinityDb, 20.0f * std::log10 (gain)) : minusInfinityDb;
}

} // namespace skp::dsp
