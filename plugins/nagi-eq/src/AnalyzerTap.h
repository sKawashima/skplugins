#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace nagi
{

/**
    オーディオスレッドから UI へ、アナライザー用の信号を渡すリングバッファ。

    オーディオスレッドは書くだけで、ロックもメモリの確保もしない。UI は直近の信号を読む。
    読んでいる途中に上書きされることがあるが、表示用なので構わない。
    要素は atomic にして (relaxed で読み書きする)、その上書きがデータ競合 (未定義動作) にならないようにする
*/
class AnalyzerTap
{
public:
    static constexpr int size = 1 << 15;

    void push (const float* left, const float* right, int numSamples) noexcept
    {
        auto w = writePos.load (std::memory_order_relaxed);
        for (int i = 0; i < numSamples; ++i)
        {
            const float x = right != nullptr ? 0.5f * (left[i] + right[i]) : left[i];
            buffer[w & (size - 1)].store (x, std::memory_order_relaxed);
            ++w;
        }
        writePos.store (w, std::memory_order_release);
    }

    /** 直近の numSamples を dest に古い順に写す。numSamples は size 以下 */
    void readLatest (float* dest, int numSamples) const noexcept
    {
        const auto w = writePos.load (std::memory_order_acquire);
        const auto start = w - static_cast<std::uint32_t> (numSamples);
        for (int i = 0; i < numSamples; ++i)
            dest[i] = buffer[(start + static_cast<std::uint32_t> (i)) & (size - 1)].load (std::memory_order_relaxed);
    }

    /** これまでに書かれた数 (読む側が、新しい信号が来たかを知るため) */
    std::uint32_t written() const noexcept { return writePos.load (std::memory_order_acquire); }

private:
    std::array<std::atomic<float>, size> buffer{};
    // オーディオスレッドでロックを取らないよう、ロック無しで扱える環境に限る
    static_assert (std::atomic<float>::is_always_lock_free);
    std::atomic<std::uint32_t> writePos{0};
};

} // namespace nagi
