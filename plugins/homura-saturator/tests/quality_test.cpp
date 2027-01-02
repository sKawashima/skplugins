// HOMURA Saturator の音質評価。プロセッサーの processBlock に試験信号を通して測り、PR #37 で決めた基準と比べる。
// サンプルレートは 48 kHz、ブロックは 512 サンプル、ステレオ (左右に同じ信号を入れ、左を測る)
#include "Parameters.h"
#include "PluginProcessor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <complex>
#include <functional>
#include <limits>
#include <random>
#include <skp/dsp/dc_blocker.h>
#include <skp/dsp/loudness_match.h>
#include <vector>

namespace
{
constexpr double sr = 48000.0;
constexpr int blockSize = 512;
constexpr int fftOrder = 15, N = 1 << fftOrder; // 32768 点。ビンの幅は 1.465 Hz
constexpr double pi = 3.14159265358979323846;

/** dB。無音 (0) は -300 dB にする。NaN と無限大は、基準との比べが必ず落ちるよう NaN のまま返す */
double dbOf (double lin)
{
    if (! std::isfinite (lin))
        return std::numeric_limits<double>::quiet_NaN();
    return lin > 0.0 ? 20.0 * std::log10 (lin) : -300.0;
}
double binHz (int k) { return k * sr / N; }

/** 測るためのプラグイン。パラメータを決めてから prepareToPlay する */
struct Plugin
{
    HomuraSaturatorProcessor p;

    Plugin (float driveDb, float characterPercent, bool link, float outputDb = 0.0f)
    {
        set (homura::param::drive, driveDb);
        set (homura::param::character, characterPercent);
        set (homura::param::link, link ? 1.0f : 0.0f);
        set (homura::param::outputGain, outputDb);
        p.setPlayConfigDetails (2, 2, sr, blockSize);
        p.prepareToPlay (sr, blockSize);
    }
    void set (const char* id, float value)
    {
        auto* prm = p.parameters.getParameter (id);
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
    }
    int latency() const { return p.getLatencySamples(); }

    /** 信号を左右に入れて処理し、左を返す。beforeBlock はブロックごとに処理の前に呼ぶ (パラメータを動かす試験用) */
    std::vector<float> run (const std::vector<float>& x, const std::function<void (int)>& beforeBlock = {})
    {
        std::vector<float> y (x.size());
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        for (size_t start = 0, b = 0; start < x.size(); start += blockSize, ++b)
        {
            const int n = static_cast<int> (std::min<size_t> (blockSize, x.size() - start));
            buffer.setSize (2, n, false, false, true);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < n; ++i)
                    buffer.setSample (ch, i, x[start + static_cast<size_t> (i)]);
            if (beforeBlock)
                beforeBlock (static_cast<int> (b));
            p.processBlock (buffer, midi);
            for (int i = 0; i < n; ++i)
                y[start + static_cast<size_t> (i)] = buffer.getSample (0, i);
        }
        return y;
    }
};

/** JUCE の初期化 (プロセッサーを作る前に要る)。テスト全体で 1 回 */
void initialiseJuce()
{
    static juce::ScopedJuceInitialiser_GUI init;
}

/** FFT のビン bin にぴったり合うサイン波 (窓をかけずに分析できる) */
std::vector<float> sine (int bin, double amplitude, size_t length)
{
    std::vector<float> x (length);
    for (size_t i = 0; i < length; ++i)
        x[i] = static_cast<float> (amplitude * std::sin (2.0 * pi * bin * static_cast<double> (i) / N));
    return x;
}

/** start から N 点の振幅スペクトル (各ビンのサイン波の振幅)。窓はかけない */
std::vector<double> amplitudes (const std::vector<float>& y, size_t start)
{
    juce::dsp::FFT fft (fftOrder);
    std::vector<std::complex<float>> in (N), out (N);
    for (int i = 0; i < N; ++i)
        in[static_cast<size_t> (i)] = y[start + static_cast<size_t> (i)];
    fft.perform (in.data(), out.data(), false);
    std::vector<double> a (N / 2 + 1);
    for (int k = 0; k <= N / 2; ++k)
        a[static_cast<size_t> (k)] = std::abs (out[static_cast<size_t> (k)]) * (k == 0 ? 1.0 : 2.0) / N;
    return a;
}

/** ITU-R BS.1770 の K 特性を通した実効値 (dB)。from 以降を測る */
double loudnessDb (const std::vector<float>& y, size_t from)
{
    skp::dsp::KWeighting k;
    k.prepare (sr);
    double power = 0.0;
    size_t n = 0;
    for (size_t i = 0; i < y.size(); ++i)
    {
        const double v = k.process (y[i]);
        if (i >= from)
        {
            power += v * v;
            ++n;
        }
    }
    return 10.0 * std::log10 (power / static_cast<double> (n) + 1e-30) - 0.691;
}

std::vector<float> scaleToRms (const std::vector<double>& v, double rmsDb)
{
    double power = 0.0;
    for (const double s : v)
        power += s * s;
    const double g = std::pow (10.0, rmsDb / 20.0) / std::sqrt (power / static_cast<double> (v.size()));
    std::vector<float> x (v.size());
    for (size_t i = 0; i < v.size(); ++i)
        x[i] = static_cast<float> (v[i] * g);
    return x;
}

/** ピンクノイズ (Paul Kellet のフィルター)。実効値を rmsDb dBFS にする */
std::vector<float> pinkNoise (double rmsDb, size_t length, unsigned seed)
{
    std::mt19937 rng (seed);
    std::normal_distribution<double> nd;
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    std::vector<double> v (length);
    for (auto& s : v)
    {
        const double w = nd (rng);
        b0 = 0.99886 * b0 + w * 0.0555179;
        b1 = 0.99332 * b1 + w * 0.0750759;
        b2 = 0.96900 * b2 + w * 0.1538520;
        b3 = 0.86650 * b3 + w * 0.3104856;
        b4 = 0.55000 * b4 + w * 0.5329522;
        b5 = -0.7616 * b5 - w * 0.0168980;
        s = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362;
        b6 = w * 0.115926;
    }
    return scaleToRms (v, rmsDb);
}

/** 楽器らしい信号: 0.5 秒ごとに減衰するベース (110 Hz と倍音) + 和音 + 薄いピンクノイズ。実効値を rmsDb dBFS にする */
std::vector<float> program (double rmsDb, size_t length)
{
    const auto noise = pinkNoise (-40.0, length, 7);
    std::vector<double> v (length);
    for (size_t i = 0; i < length; ++i)
    {
        const double t = static_cast<double> (i) / sr, env = std::exp (-std::fmod (t, 0.5) * 5.0);
        v[i] = env * (std::sin (2 * pi * 110 * t) + 0.3 * std::sin (2 * pi * 220 * t) + 0.15 * std::sin (2 * pi * 330 * t))
               + 0.15 * (std::sin (2 * pi * 329.6 * t) + std::sin (2 * pi * 415.3 * t) + std::sin (2 * pi * 493.9 * t))
               + noise[i] * 3.0;
    }
    return scaleToRms (v, rmsDb);
}

constexpr size_t settle = 16384;      // 測り始めるまでに流すサンプル数 (フィルターとパラメータが落ち着くまで)
constexpr int f1k = 683;              // 1000.5 Hz
constexpr double minusEighteen = 0.12589254117941673; // -18 dBFS のピーク (サイン波の振幅)

/** 1 kHz のサイン波を通したときの、基音に対する 2〜6 倍音 (dB) と THD (%) */
struct Harmonics
{
    std::array<double, 5> db{};
    double thdPercent = 0.0;
};
Harmonics measureHarmonics (float driveDb, float characterPercent, double amplitude)
{
    // 倍音は基音との比なので、LINK の倍率によらない。LINK は OFF で測る
    // (ON だと倍率が 1 秒かけて動き、窓をかけない分析では、測る区間の中で振幅が動いたぶんが倍音の位置にも漏れる)
    Plugin pl (driveDb, characterPercent, false);
    const auto a = amplitudes (pl.run (sine (f1k, amplitude, settle + N)), settle);
    Harmonics h;
    double power = 0.0;
    for (int k = 2; k <= 9; ++k)
    {
        const double v = a[static_cast<size_t> (k * f1k)];
        power += v * v;
        if (k <= 6)
            h.db[static_cast<size_t> (k - 2)] = dbOf (v / a[f1k]);
    }
    h.thdPercent = 100.0 * std::sqrt (power) / a[f1k];
    return h;
}
} // namespace

TEST_CASE ("遅延: 報告した値と、インパルスで測った値が一致する")
{
    initialiseJuce();
    Plugin pl (0.0f, 50.0f, true);
    std::vector<float> x (8192, 0.0f);
    x[1000] = 0.01f;
    const auto y = pl.run (x);
    const auto peak = std::max_element (y.begin(), y.end(), [] (float a, float b) { return std::abs (a) < std::abs (b); });
    CHECK (static_cast<int> (peak - y.begin()) - 1000 == pl.latency());
}

TEST_CASE ("遅延: 20 Hz〜16 kHz で、周波数による遅延の差が 0.05 サンプル以内")
{
    initialiseJuce();
    std::vector<double> delays;
    for (const int bin : {14, 683, 3413, 6827, 10923}) // 20.5 Hz / 1 kHz / 5 kHz / 10 kHz / 16 kHz
    {
        Plugin pl (0.0f, 50.0f, true);
        const auto x = sine (bin, 0.01, settle + N);
        const auto y = pl.run (x);
        std::complex<double> xs = 0, ys = 0;
        for (int i = 0; i < N; ++i)
        {
            const auto w = std::polar (1.0, -2.0 * pi * bin * i / N);
            xs += static_cast<double> (x[settle + static_cast<size_t> (i)]) * w;
            ys += static_cast<double> (y[settle + static_cast<size_t> (i)]) * w;
        }
        double phase = std::arg (xs) - std::arg (ys);
        const double period = N / static_cast<double> (bin);
        double delay = std::fmod (phase / (2.0 * pi) * period, period);
        while (delay < pl.latency() - period / 2.0)
            delay += period;
        while (delay > pl.latency() + period / 2.0)
            delay -= period;
        INFO (binHz (bin) << " Hz: " << delay << " サンプル");
        delays.push_back (delay);
    }
    // 20 Hz は直流を取り除くフィルター (HomuraSaturatorProcessor::dcCutoffHz) の位相のずれを含むので、差は 1 kHz 以上の中で見る
    const auto [mn, mx] = std::minmax_element (delays.begin() + 1, delays.end());
    INFO ("1 kHz 以上の遅延の幅: " << *mn << " 〜 " << *mx);
    CHECK (*mx - *mn <= 0.05);
}

TEST_CASE ("Drive 0 dB: 30 Hz〜20 kHz の周波数特性が ±0.1 dB 以内")
{
    initialiseJuce();
    for (const int bin : {21, 34, 68, 683, 3413, 6827, 10923, 13653}) // 30.8 Hz〜20 kHz
    {
        Plugin pl (0.0f, 50.0f, true);
        const auto a = amplitudes (pl.run (sine (bin, 0.01, settle + N)), settle);
        const double gainDb = dbOf (a[static_cast<size_t> (bin)] / 0.01);
        INFO (binHz (bin) << " Hz: " << gainDb << " dB");
        CHECK (std::abs (gainDb) <= 0.1);
    }
}

TEST_CASE ("Drive 0 dB: 原音との差 (ヌル) が、20 kHz までのどの帯域でも -40 dB 以下")
{
    initialiseJuce();
    for (const float character : {0.0f, 50.0f, 100.0f})
    {
        Plugin pl (0.0f, character, true);
        const auto x = program (-40.0, 96000);
        const auto y = pl.run (x);
        // 直流を取り除くフィルターの位相のずれは耳にわからないので、比べる原音にも同じフィルターを通す
        skp::dsp::DcBlocker dc;
        dc.prepare (sr, HomuraSaturatorProcessor::dcCutoffHz);
        std::vector<float> ref (x.size());
        for (size_t i = 0; i < x.size(); ++i)
            ref[i] = dc.process (x[i]);

        juce::dsp::FFT fft (fftOrder);
        std::vector<std::complex<float>> a (N), b (N), A (N), B (N);
        const size_t from = 40000, lat = static_cast<size_t> (pl.latency());
        for (int i = 0; i < N; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * pi * i / N);
            const size_t j = from + static_cast<size_t> (i);
            a[static_cast<size_t> (i)] = static_cast<float> (w * ref[j]);
            b[static_cast<size_t> (i)] = static_cast<float> (w * (y[j + lat] - ref[j]));
        }
        fft.perform (a.data(), A.data(), false);
        fft.perform (b.data(), B.data(), false);
        const double edges[] = {20, 200, 1000, 5000, 10000, 20000};
        for (int e = 0; e < 5; ++e)
        {
            double pr = 0, pe = 0;
            for (int k = static_cast<int> (edges[e] / (sr / N)); k < static_cast<int> (edges[e + 1] / (sr / N)); ++k)
            {
                pr += std::norm (A[static_cast<size_t> (k)]);
                pe += std::norm (B[static_cast<size_t> (k)]);
            }
            const double nullDb = 10.0 * std::log10 (pe / pr);
            INFO ("Character " << character << "%, " << edges[e] << "〜" << edges[e + 1] << " Hz: " << nullDb << " dB");
            CHECK (nullDb <= -40.0);
        }
    }
}

TEST_CASE ("Drive 0 dB: -18 dBFS の 1 kHz で THD が 0.3% 以下")
{
    initialiseJuce();
    for (const float character : {0.0f, 50.0f, 100.0f})
    {
        const auto h = measureHarmonics (0.0f, character, minusEighteen);
        INFO ("Character " << character << "%: THD " << h.thdPercent << "%");
        CHECK (h.thdPercent <= 0.3);
    }
}

TEST_CASE ("倍音: Analog (Character 0%) の偶数倍音は -100 dB 以下")
{
    initialiseJuce();
    for (const double level : {-18.0, -12.0, -6.0})
        for (const float drive : {0.0f, 6.0f, 12.0f, 18.0f, 24.0f})
        {
            const auto h = measureHarmonics (drive, 0.0f, std::pow (10.0, level / 20.0));
            INFO (level << " dBFS, Drive " << drive << " dB: 2 倍 " << h.db[0] << " / 4 倍 " << h.db[2] << " / 6 倍 " << h.db[4]);
            CHECK (std::max ({h.db[0], h.db[2], h.db[4]}) <= -100.0);
        }
}

TEST_CASE ("倍音: Tube (Character 100%) は、-18 dBFS・Drive 6 dB 以上で 2 倍音が 3 倍音の -6 dB 以内")
{
    initialiseJuce();
    for (const float drive : {6.0f, 12.0f, 18.0f, 24.0f})
    {
        const auto h = measureHarmonics (drive, 100.0f, minusEighteen);
        INFO ("Drive " << drive << " dB: 2 倍 " << h.db[0] << " dB / 3 倍 " << h.db[1] << " dB");
        CHECK (h.db[0] - h.db[1] >= -6.0);
    }
}

TEST_CASE ("エイリアス: Drive 24 dB・-6 dBFS で、9 kHz 以下の音は -70 dB 以下、15 kHz の音は -50 dB 以下")
{
    initialiseJuce();
    // 20 kHz までに出た、倍音の位置以外の成分の合計 (基音に対する大きさ)。倍音と同じ理由で LINK は OFF で測る
    for (const auto [bin, limit] : {std::pair{3413, -70.0}, std::pair{6144, -70.0}, std::pair{10240, -50.0}}) // 5 / 9 / 15 kHz
        for (const float character : {0.0f, 100.0f})
        {
            Plugin pl (24.0f, character, false);
            const auto a = amplitudes (pl.run (sine (bin, 0.5, settle + N)), settle);
            std::vector<bool> harmonic (N / 2 + 1, false);
            for (int k = 1; k * bin <= N / 2; ++k)
                harmonic[static_cast<size_t> (k * bin)] = true;
            double power = 0.0;
            const int top = static_cast<int> (20000.0 / (sr / N));
            for (int k = 20; k <= top; ++k) // 30 Hz 未満は直流を取り除くフィルターの影響があるので除く
                if (! harmonic[static_cast<size_t> (k)])
                    power += a[static_cast<size_t> (k)] * a[static_cast<size_t> (k)];
            const double aliasDb = dbOf (std::sqrt (power) / a[static_cast<size_t> (bin)]);
            INFO (binHz (bin) << " Hz, Character " << character << "%: " << aliasDb << " dB");
            CHECK (aliasDb <= limit);
        }
}

TEST_CASE ("直流: Tube・Drive 24 dB・-6 dBFS でも -80 dBFS 以下")
{
    initialiseJuce();
    Plugin pl (24.0f, 100.0f, true);
    const size_t from = settle * 8;
    const auto y = pl.run (sine (68, 0.5, from + N)); // 100 Hz
    double mean = 0.0;
    for (size_t i = from; i < y.size(); ++i)
        mean += y[i];
    mean /= N;
    INFO ("直流: " << dbOf (std::abs (mean)) << " dBFS");
    CHECK (dbOf (std::abs (mean)) <= -80.0);
}

TEST_CASE ("クリック: Drive を 0 から 24 dB に急に動かしても、高域のピークが落ち着いた後より 3 dB を超えて大きくならない")
{
    initialiseJuce();
    // LINK は OFF で測る。ON だと、LINK が 1 秒かけて音量をそろえるあいだ「落ち着いた後」の音量が動き続けるため
    Plugin pl (0.0f, 50.0f, false);
    const int jumpBlock = 47;
    const auto y = pl.run (sine (f1k, minusEighteen, 48000), [&] (int b) {
        if (b == jumpBlock)
            pl.set (homura::param::drive, 24.0f);
    });
    // 差分を 4 回とって高域だけを残す。Drive を上げると倍音そのものが増えるので、落ち着いた後 (200 ms 後から 50 ms) と比べる
    std::vector<double> h (y.begin(), y.end());
    for (int pass = 0; pass < 4; ++pass)
    {
        double prev = 0.0;
        for (auto& v : h)
        {
            const double c = v;
            v -= prev;
            prev = c;
        }
    }
    const auto peakIn = [&] (size_t a, size_t b) {
        double p = 0.0;
        for (size_t i = a; i < b; ++i)
            p = std::max (p, std::abs (h[i]));
        return p;
    };
    const size_t at = static_cast<size_t> (jumpBlock * blockSize);
    const double riseDb = dbOf (peakIn (at, at + 2400) / peakIn (at + 9600, at + 12000));
    INFO ("動かした直後 / 落ち着いた後: " << riseDb << " dB");
    CHECK (riseDb <= 3.0);
}

TEST_CASE ("LINK: -18 dBFS の素材で、LINK の前後の聴こえる音量の差が ±1 dB 以内")
{
    initialiseJuce();
    // LINK は音量を 1 秒の時定数で追うので、3 秒流してから 5 秒測る
    const size_t length = static_cast<size_t> (8 * sr), from = static_cast<size_t> (3 * sr);
    for (const bool pink : {true, false})
        for (const float drive : {6.0f, 12.0f, 24.0f})
            for (const float character : {0.0f, 50.0f, 100.0f})
            {
                Plugin pl (drive, character, true);
                const auto x = pink ? pinkNoise (-18.0, length, 3) : program (-18.0, length);
                const double diffDb = loudnessDb (pl.run (x), from) - loudnessDb (x, from);
                INFO ((pink ? "ピンクノイズ" : "楽器らしい信号") << ", Drive " << drive << " dB, Character " << character
                                                              << "%: " << diffDb << " dB");
                CHECK (std::abs (diffDb) <= 1.0);
            }
}

// 処理にかかった時間で決まるので、CI (ほかのジョブと共有するマシン) では合否に入れず、倍率を出すだけにする (PR #37)。
// 既定の実行からは外し ([.speed])、CI では homura_saturator_speed として別に流してログに出す。
// 合否を見るときは、手元で HOMURA_CHECK_SPEED=1 を付けて "[.speed]" を指定して流す
TEST_CASE ("重さ: ステレオ 48 kHz を実時間の 20 倍以上の速さで処理できる", "[.speed]")
{
    initialiseJuce();
    Plugin pl (12.0f, 50.0f, true);
    const auto x = program (-18.0, static_cast<size_t> (10 * sr));
    const auto t0 = std::chrono::steady_clock::now();
    pl.run (x);
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::cout << "HOMURA Saturator の処理の速さ: 実時間の " << 10.0 / seconds << " 倍 (基準は 20 倍以上)" << std::endl;
    if (std::getenv ("HOMURA_CHECK_SPEED") != nullptr)
        CHECK (10.0 / seconds >= 20.0);
}

TEST_CASE ("バイパス中も、報告した遅延と同じだけ遅らせる")
{
    initialiseJuce();
    Plugin pl (12.0f, 50.0f, true);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    buffer.clear();
    buffer.setSample (0, 100, 1.0f);
    buffer.setSample (1, 100, 1.0f);
    pl.p.processBlockBypassed (buffer, midi);
    for (int ch = 0; ch < 2; ++ch)
    {
        CHECK (buffer.getSample (ch, 100 + pl.latency()) == Catch::Approx (1.0f));
        CHECK (buffer.getSample (ch, 100) == Catch::Approx (0.0f));
    }
}

TEST_CASE ("LINK: 左右が逆相の素材でも、音量をそろえる (倍率が振り切れない)")
{
    initialiseJuce();
    Plugin pl (12.0f, 100.0f, true);
    const size_t length = static_cast<size_t> (8 * sr), from = static_cast<size_t> (3 * sr);
    const auto x = program (-18.0, length);
    std::vector<float> left (x.size()), right (x.size());
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    for (size_t start = 0; start < x.size(); start += blockSize)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            buffer.setSample (0, i, x[start + static_cast<size_t> (i)]);
            buffer.setSample (1, i, -x[start + static_cast<size_t> (i)]);
        }
        pl.p.processBlock (buffer, midi);
        for (int i = 0; i < blockSize; ++i)
        {
            left[start + static_cast<size_t> (i)] = buffer.getSample (0, i);
            right[start + static_cast<size_t> (i)] = buffer.getSample (1, i);
        }
    }
    std::vector<float> negated (x.size());
    for (size_t i = 0; i < x.size(); ++i)
        negated[i] = -x[i];
    const double diffL = loudnessDb (left, from) - loudnessDb (x, from), diffR = loudnessDb (right, from) - loudnessDb (negated, from);
    INFO ("左 " << diffL << " dB, 右 " << diffR << " dB");
    CHECK (std::abs (diffL) <= 1.0);
    CHECK (std::abs (diffR) <= 1.0);
}

TEST_CASE ("パラメータの文字入力で \"nan\" を入れても、有限の値 (初期値) になる")
{
    initialiseJuce();
    Plugin pl (6.0f, 50.0f, true);
    for (const char* id : {homura::param::drive, homura::param::character, homura::param::outputGain})
    {
        auto* prm = pl.p.parameters.getParameter (id);
        const float v = prm->getValueForText ("nan");
        INFO (id << ": " << v);
        CHECK (std::isfinite (v));
        CHECK (v == Catch::Approx (prm->getDefaultValue()));
    }
}

TEST_CASE ("入力に NaN や無限大が入っても、そのあとの出力は有限に戻る")
{
    initialiseJuce();
    Plugin pl (12.0f, 100.0f, true);
    auto x = program (-18.0, static_cast<size_t> (2 * sr));
    x[5000] = std::numeric_limits<float>::quiet_NaN();
    x[5001] = std::numeric_limits<float>::infinity();
    const auto y = pl.run (x);
    bool finiteAfter = true;
    for (size_t i = 24000; i < y.size(); ++i)
        finiteAfter = finiteAfter && std::isfinite (y[i]);
    CHECK (finiteAfter);
}

TEST_CASE ("バイパスを切り替えても、音が途切れない (続いている)")
{
    initialiseJuce();
    // Drive 0 dB・LINK OFF なら、処理した音も遅らせた入力とほぼ同じなので、切り替えの前後で波がつながるはず。
    // 途切れる (無音が入る・古い音が出る) と、サンプルどうしの差が、サイン波の最大の傾きよりずっと大きくなる
    Plugin pl (0.0f, 50.0f, false);
    const double amp = 0.25;
    const auto x = sine (f1k, amp, static_cast<size_t> (blockSize * 40));
    std::vector<float> y (x.size());
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    for (int b = 0; b < 40; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                buffer.setSample (ch, i, x[static_cast<size_t> (b * blockSize + i)]);
        const bool bypass = (b >= 12 && b < 20) || (b >= 28 && b < 30); // 2 回バイパスする
        if (bypass)
            pl.p.processBlockBypassed (buffer, midi);
        else
            pl.p.processBlock (buffer, midi);
        for (int i = 0; i < blockSize; ++i)
            y[static_cast<size_t> (b * blockSize + i)] = buffer.getSample (0, i);
    }
    const double maxSlope = amp * 2.0 * pi * binHz (f1k) / sr; // サイン波の 1 サンプルあたりの最大の変化
    double maxJump = 0.0;
    for (size_t i = static_cast<size_t> (blockSize * 8); i + 1 < y.size(); ++i)
        maxJump = std::max (maxJump, static_cast<double> (std::abs (y[i + 1] - y[i])));
    INFO ("最大の変化 " << maxJump << " (サイン波の最大の傾き " << maxSlope << ")");
    CHECK (maxJump <= maxSlope * 1.2);
}
