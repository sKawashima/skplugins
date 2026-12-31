#pragma once

// アニメーション GIF を全フレーム展開する。JUCE に依存しない (単体テストを JUCE 抜きでビルドするため)。
// JUCE の GIFImageFormat は最初の 1 フレームしか読まないので、自前で持つ

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace beatgif
{

struct GifAnimation
{
    int width = 0;
    int height = 0;
    // フレームごとの、画面全体 (width × height) に重ね終えた画素。RGBA の順で 1 画素 4 バイト、アルファは乗算していない
    std::vector<std::vector<std::uint8_t>> frames;
    // フレームごとの表示時間 (ミリ秒)。0.01 秒以下は 0.1 秒にしてある (ブラウザと同じ扱い)
    std::vector<int> delaysMs;
};

enum class GifError
{
    none,
    notGif,    // GIF の見出しが無い
    corrupt,   // 1 フレームも読めない
    tooLarge,  // 展開後のサイズが上限を超える
    cancelled, // shouldStop が true を返したので途中でやめた
};

struct GifDecodeResult
{
    GifAnimation animation;
    GifError error = GifError::none;
};

// 展開後のサイズの既定の上限 (Issue #7 で決めた 512 MB)
inline constexpr std::size_t defaultMaxDecodedBytes = std::size_t{512} * 1024 * 1024;

// data の GIF を展開する。展開後の全フレームの合計 (展開の途中で使う色番号の領域を含む) が
// maxDecodedBytes を超えたら tooLarge を返す。
// 途中で壊れていても、それまでに読めたフレームがあれば、それを返す (ブラウザと同じく寛容に読む)。
// shouldStop はフレームごとと展開の途中で呼び、true を返したら cancelled で抜ける
GifDecodeResult decodeGif (const std::uint8_t* data, std::size_t size,
                           std::size_t maxDecodedBytes = defaultMaxDecodedBytes,
                           const std::function<bool()>& shouldStop = {});

} // namespace beatgif
