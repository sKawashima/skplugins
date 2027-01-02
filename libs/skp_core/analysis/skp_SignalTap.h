#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace skp::core
{

/**
    オーディオスレッドから UI へ、表示用の信号を渡すリングバッファ。numStreams 本の信号を、
    同じ時刻のサンプルとしてまとめて書く (入力と出力を比べる表示で、読む位置がずれないように)。

    オーディオスレッドは書くだけで、ロックもメモリの確保もしない。UI は直近の信号を読む。
    読んでいる途中に上書きされることがあるが、表示用なので構わない。
    要素は atomic にして (relaxed で読み書きする)、その上書きがデータ競合 (未定義動作) にならないようにする
*/
template <int numStreams>
class SignalTap
{
public:
    static_assert (numStreams >= 1);
    static constexpr int size = 1 << 15;

    /** 1 サンプル分の値を書く (オーディオスレッド)。読む側に見せるのは publish() のとき */
    void pushSample (const std::array<float, numStreams>& values) noexcept
    {
        const auto i = pos & (size - 1);
        for (int s = 0; s < numStreams; ++s)
            buffers[static_cast<std::size_t> (s)][i].store (values[static_cast<std::size_t> (s)],
                                                             std::memory_order_relaxed);
        ++pos;
    }

    /** 書いた分を読む側に見せる (オーディオスレッド。1 ブロック書き終えたら呼ぶ) */
    void publish() noexcept { writePos.store (pos, std::memory_order_release); }

    /** 左右 (right が nullptr ならモノ) を平均して 1 本目に書き、公開する。numStreams が 1 のときだけ使う */
    void push (const float* left, const float* right, int numSamples) noexcept
    {
        static_assert (numStreams == 1);
        for (int i = 0; i < numSamples; ++i)
            pushSample ({right != nullptr ? 0.5f * (left[i] + right[i]) : left[i]});
        publish();
    }

    /** stream 本目の直近の numSamples を dest に古い順に写す。numSamples は size 以下 */
    void readLatest (int stream, float* dest, int numSamples) const noexcept
    {
        const auto w = writePos.load (std::memory_order_acquire);
        readAt (w, stream, dest, numSamples);
    }

    /**
        written() が返した位置 w までの直近の numSamples を写す。
        複数の信号を同じ時刻で読むときは、written() を 1 回だけ読んで、それぞれこれで読む
    */
    void readAt (std::uint32_t w, int stream, float* dest, int numSamples) const noexcept
    {
        const auto start = w - static_cast<std::uint32_t> (numSamples);
        const auto& b = buffers[static_cast<std::size_t> (stream)];
        for (int i = 0; i < numSamples; ++i)
            dest[i] = b[(start + static_cast<std::uint32_t> (i)) & (size - 1)].load (std::memory_order_relaxed);
    }

    /** これまでに公開された数 (読む側が、新しい信号が来たかを知るため) */
    std::uint32_t written() const noexcept { return writePos.load (std::memory_order_acquire); }

private:
    std::array<std::array<std::atomic<float>, size>, numStreams> buffers{};
    // オーディオスレッドでロックを取らないよう、ロック無しで扱える環境に限る
    static_assert (std::atomic<float>::is_always_lock_free);
    std::uint32_t pos = 0; // オーディオスレッドだけが触る
    std::atomic<std::uint32_t> writePos{0};
};

} // namespace skp::core
