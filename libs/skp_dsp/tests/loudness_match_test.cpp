#include <skp/dsp/loudness_match.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using Catch::Approx;

TEST_CASE ("K 特性の係数は、48 kHz で ITU-R BS.1770 の表の値になる", "[loudness]")
{
    skp::dsp::KWeighting k;
    k.prepare (48000.0);
    CHECK (k.shelf.b0 == Approx (1.53512485958697).margin (1e-6));
    CHECK (k.shelf.b1 == Approx (-2.69169618940638).margin (1e-6));
    CHECK (k.shelf.b2 == Approx (1.19839281085285).margin (1e-6));
    CHECK (k.shelf.a1 == Approx (-1.69065929318241).margin (1e-6));
    CHECK (k.shelf.a2 == Approx (0.73248077421585).margin (1e-6));
    CHECK (k.highPass.a1 == Approx (-1.99004745483398).margin (1e-6));
    CHECK (k.highPass.a2 == Approx (0.99007225036621).margin (1e-6));
}

namespace
{
/** reference に 1 kHz のサイン波、target にその scale 倍を渡し続けたあとの倍率 */
float settledGain (double sampleRate, float amplitude, float scale, double seconds)
{
    skp::dsp::LoudnessMatch m;
    m.prepare (sampleRate, 1.0);
    float g = 1.0f;
    const int n = static_cast<int> (seconds * sampleRate);
    for (int i = 0; i < n; ++i)
    {
        const float x = amplitude * static_cast<float> (std::sin (2.0 * std::numbers::pi * 1000.0 * i / sampleRate));
        g = m.process (x, x * scale);
    }
    return g;
}
} // namespace

TEST_CASE ("LoudnessMatch は、target の音量を reference にそろえる倍率に落ち着く", "[loudness]")
{
    for (const double sr : {44100.0, 48000.0, 96000.0})
    {
        CHECK (settledGain (sr, 0.25f, 0.5f, 8.0) == Approx (2.0).epsilon (0.01));
        CHECK (settledGain (sr, 0.25f, 2.0f, 8.0) == Approx (0.5).epsilon (0.01));
    }
}

TEST_CASE ("LoudnessMatch は、無音では 1 倍で、倍率を ±24 dB に収める", "[loudness]")
{
    CHECK (settledGain (48000.0, 0.0f, 0.5f, 1.0) == Approx (1.0));
    CHECK (settledGain (48000.0, 0.25f, 1.0e-4f, 8.0) == Approx (std::pow (10.0, 24.0 / 20.0)).epsilon (1e-4));
}

TEST_CASE ("LoudnessMatch は、時定数 1 秒で追う", "[loudness]")
{
    // 同じ音量で落ち着かせてから target を 0.5 倍にすると、1 秒後の target の平均パワーは 1 から 0.25 へ 63% 近づいている
    const double sr = 48000.0;
    skp::dsp::LoudnessMatch m;
    m.prepare (sr, 1.0);
    float g = 1.0f;
    for (int i = 0; i < static_cast<int> (9.0 * sr); ++i)
    {
        const float x = 0.25f * static_cast<float> (std::sin (2.0 * std::numbers::pi * 1000.0 * i / sr));
        g = m.process (x, i < static_cast<int> (8.0 * sr) ? x : x * 0.5f);
    }
    const double decay = std::exp (-1.0);
    CHECK (g == Approx (1.0 / std::sqrt (decay + 0.25 * (1.0 - decay))).epsilon (0.01));
}

TEST_CASE ("LoudnessMatch は、チャンネルごとのパワーを足して比べる (逆相のステレオでも振り切れない)", "[loudness]")
{
    const double sr = 48000.0;
    skp::dsp::LoudnessMatch m;
    m.prepare (sr, 1.0);
    float g = 1.0f;
    for (int i = 0; i < static_cast<int> (8.0 * sr); ++i)
    {
        const float x = 0.25f * static_cast<float> (std::sin (2.0 * std::numbers::pi * 1000.0 * i / sr));
        const float reference[] = {x, -x}, target[] = {x * 0.5f, -x * 0.5f};
        g = m.process (reference, target, 2);
    }
    CHECK (g == Approx (2.0).epsilon (0.01));
}
