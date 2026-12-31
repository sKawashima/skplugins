#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

/**
    オーディオスレッドから画面へ、表示用の信号を渡す入れ物。
    オーディオスレッドは書くだけで、ロックもメモリの確保もしない。画面は直近のものを読む。
    読んでいる途中に上書きされることがあるが、表示用なので構わない
*/
namespace kowane
{

/** スペクトル用。ハイパスと De-esser の BEFORE / AFTER (左右の平均) を、サンプルのまま渡すリングバッファ */
class SpectrumTap
{
public:
    enum Stream
    {
        hpBefore,
        hpAfter,
        deessBefore,
        deessAfter,
        numStreams
    };
    static constexpr int size = 1 << 14;

    /** 1 サンプル分の 4 つの値を書く。全部書いてから進める */
    void push (float a, float b, float c, float d) noexcept
    {
        const auto i = pos & (size - 1);
        buffers[hpBefore][i] = a;
        buffers[hpAfter][i] = b;
        buffers[deessBefore][i] = c;
        buffers[deessAfter][i] = d;
        ++pos;
    }

    /** 1 ブロック書き終えたら呼ぶ */
    void publish() noexcept { written.store (pos, std::memory_order_release); }

    /** 直近の numSamples を dest に古い順に写す。numSamples は size 以下 */
    void readLatest (Stream s, float* dest, int numSamples) const noexcept
    {
        const auto w = written.load (std::memory_order_acquire);
        const auto start = w - static_cast<std::uint32_t> (numSamples);
        for (int i = 0; i < numSamples; ++i)
            dest[i] = buffers[s][(start + static_cast<std::uint32_t> (i)) & (size - 1)];
    }

private:
    std::array<std::array<float, size>, numStreams> buffers{};
    std::uint32_t pos = 0; // オーディオスレッドだけが触る
    std::atomic<std::uint32_t> written{0};
};

/**
    波形用。ゲートとコンプの BEFORE / AFTER を、一定の長さ (列) ごとのピークにまとめて渡す。
    4 秒を columns 列で表す (Issue #20: 履歴は直近 4 秒)
*/
class WaveTap
{
public:
    static constexpr int columns = 160;
    static constexpr double historySeconds = 4.0;
    static constexpr int capacity = 256; // columns より大きい 2 のべき乗

    struct Column
    {
        float gateBefore = 0, gateAfter = 0, compBefore = 0, compAfter = 0;
    };

    void prepare (double sampleRate) noexcept
    {
        samplesPerColumn = std::max (1, static_cast<int> (sampleRate * historySeconds / columns));
        counter = 0;
        current = {};
    }

    void push (float gateBefore, float gateAfter, float compBefore, float compAfter) noexcept
    {
        current.gateBefore = std::max (current.gateBefore, gateBefore);
        current.gateAfter = std::max (current.gateAfter, gateAfter);
        current.compBefore = std::max (current.compBefore, compBefore);
        current.compAfter = std::max (current.compAfter, compAfter);
        if (++counter >= samplesPerColumn)
        {
            const auto w = written.load (std::memory_order_relaxed);
            ring[w & (capacity - 1)] = current;
            written.store (w + 1, std::memory_order_release);
            current = {};
            counter = 0;
        }
    }

    /** 直近の columns 列を古い順に dest に写す */
    void readLatest (std::array<Column, columns>& dest) const noexcept
    {
        const auto w = written.load (std::memory_order_acquire);
        for (int i = 0; i < columns; ++i)
        {
            const auto idx = w - static_cast<std::uint32_t> (columns - i);
            dest[static_cast<std::size_t> (i)] = (w >= static_cast<std::uint32_t> (columns - i)) ? ring[idx & (capacity - 1)] : Column{};
        }
    }

    std::uint32_t count() const noexcept { return written.load (std::memory_order_acquire); }

private:
    std::array<Column, capacity> ring{};
    std::atomic<std::uint32_t> written{0};
    int samplesPerColumn = 1, counter = 0;
    Column current{};
};

/** IN / OUT のピーク。オーディオスレッドが大きい方を残し、画面が読んで 0 に戻す */
class PeakMeter
{
public:
    void push (float v) noexcept
    {
        if (v > peak.load (std::memory_order_relaxed))
            peak.store (v, std::memory_order_relaxed);
    }
    float take() noexcept { return peak.exchange (0.0f, std::memory_order_relaxed); }

private:
    std::atomic<float> peak{0.0f};
};

} // namespace kowane
