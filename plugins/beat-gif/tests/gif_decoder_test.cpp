#include <catch2/catch_test_macros.hpp>

#include "GifDecoder.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using beatgif::decodeGif;
using beatgif::GifError;

namespace
{
using Bytes = std::vector<std::uint8_t>;

Bytes readFile (const std::string& name)
{
    std::ifstream in (std::string (BEATGIF_TEST_DATA_DIR) + "/" + name, std::ios::binary);
    REQUIRE (in.good());
    return {std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>()};
}

void put16 (Bytes& out, int v)
{
    out.push_back (static_cast<std::uint8_t> (v & 0xff));
    out.push_back (static_cast<std::uint8_t> ((v >> 8) & 0xff));
}

// 色番号の列を、辞書を使わない LZW (符号の幅が変わる前にクリア符号を挟む) で符号化する。
// 符号の幅は最小符号長 + 1 のまま変わらない
Bytes encodeUncompressed (const std::vector<int>& indices, int minCodeSize)
{
    const int clear = 1 << minCodeSize;
    const int end = clear + 1;
    const int width = minCodeSize + 1;
    const int literalsPerClear = (1 << minCodeSize) - 2;

    Bytes bits;
    std::uint32_t acc = 0;
    int accBits = 0;
    const auto put = [&] (int code)
    {
        acc |= static_cast<std::uint32_t> (code) << accBits;
        accBits += width;
        while (accBits >= 8)
        {
            bits.push_back (static_cast<std::uint8_t> (acc & 0xff));
            acc >>= 8;
            accBits -= 8;
        }
    };

    int sinceClear = literalsPerClear;
    for (const int index : indices)
    {
        if (sinceClear == literalsPerClear)
        {
            put (clear);
            sinceClear = 0;
        }
        put (index);
        ++sinceClear;
    }
    put (end);
    if (accBits > 0)
        bits.push_back (static_cast<std::uint8_t> (acc & 0xff));

    Bytes out;
    out.push_back (static_cast<std::uint8_t> (minCodeSize));
    for (std::size_t i = 0; i < bits.size(); i += 255)
    {
        const auto n = std::min<std::size_t> (255, bits.size() - i);
        out.push_back (static_cast<std::uint8_t> (n));
        out.insert (out.end(), bits.begin() + static_cast<std::ptrdiff_t> (i),
                    bits.begin() + static_cast<std::ptrdiff_t> (i + n));
    }
    out.push_back (0);
    return out;
}

struct TestFrame
{
    int left = 0, top = 0, width = 0, height = 0;
    std::vector<int> indices; // 表示の順 (インターレースのときは格納の順に並べ替えて書く)
    int delayCs = 10;
    int disposal = 0;
    int transparent = -1;
    bool interlaced = false;
};

// 4 色のパレット: 0 黒 / 1 赤 / 2 緑 / 3 青
Bytes makeGif (int width, int height, const std::vector<TestFrame>& frames)
{
    Bytes out{'G', 'I', 'F', '8', '9', 'a'};
    put16 (out, width);
    put16 (out, height);
    out.push_back (0x80 | 0x01); // グローバルパレットあり、4 色
    out.push_back (0);
    out.push_back (0);
    const std::uint8_t palette[] = {0, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255};
    out.insert (out.end(), std::begin (palette), std::end (palette));

    for (const auto& f : frames)
    {
        out.insert (out.end(), {0x21, 0xF9, 0x04});
        out.push_back (static_cast<std::uint8_t> ((f.disposal << 2) | (f.transparent >= 0 ? 1 : 0)));
        put16 (out, f.delayCs);
        out.push_back (static_cast<std::uint8_t> (f.transparent >= 0 ? f.transparent : 0));
        out.push_back (0);

        out.push_back (0x2C);
        put16 (out, f.left);
        put16 (out, f.top);
        put16 (out, f.width);
        put16 (out, f.height);
        out.push_back (f.interlaced ? 0x40 : 0x00);

        auto stored = f.indices;
        if (f.interlaced)
        {
            stored.clear();
            const int starts[] = {0, 4, 2, 1};
            const int steps[] = {8, 8, 4, 2};
            for (int pass = 0; pass < 4; ++pass)
                for (int y = starts[pass]; y < f.height; y += steps[pass])
                    for (int x = 0; x < f.width; ++x)
                        stored.push_back (f.indices[static_cast<std::size_t> (y * f.width + x)]);
        }
        const auto data = encodeUncompressed (stored, 2);
        out.insert (out.end(), data.begin(), data.end());
    }
    out.push_back (0x3B);
    return out;
}

struct Rgba
{
    int r, g, b, a;
    bool operator== (const Rgba&) const = default;
};

Rgba pixel (const beatgif::GifAnimation& anim, std::size_t frame, int x, int y)
{
    const auto* p = anim.frames[frame].data() + (static_cast<std::size_t> (y) * anim.width + x) * 4;
    return {p[0], p[1], p[2], p[3]};
}

const Rgba black{0, 0, 0, 255};
const Rgba red{255, 0, 0, 255};
const Rgba green{0, 255, 0, 255};
const Rgba blue{0, 0, 255, 255};
const Rgba clear{0, 0, 0, 0};

beatgif::GifDecodeResult decode (const Bytes& bytes, std::size_t limit = beatgif::defaultMaxDecodedBytes)
{
    return decodeGif (bytes.data(), bytes.size(), limit);
}

void checkMatchesReference (const std::string& gifName, const std::string& rgbaName, int expectedFrames)
{
    const auto gif = readFile (gifName);
    const auto reference = readFile (rgbaName);
    const auto result = decode (gif);
    REQUIRE (result.error == GifError::none);
    const auto& anim = result.animation;
    REQUIRE (static_cast<int> (anim.frames.size()) == expectedFrames);

    const auto frameBytes = static_cast<std::size_t> (anim.width) * anim.height * 4;
    REQUIRE (reference.size() == frameBytes * anim.frames.size());
    for (std::size_t f = 0; f < anim.frames.size(); ++f)
    {
        INFO ("frame " << f);
        const auto mismatch = std::mismatch (anim.frames[f].begin(), anim.frames[f].end(),
                                             reference.begin() + static_cast<std::ptrdiff_t> (f * frameBytes));
        const auto at = mismatch.first - anim.frames[f].begin();
        INFO ("first mismatching byte " << at);
        CHECK (mismatch.first == anim.frames[f].end());
    }
}
} // namespace

TEST_CASE ("ffmpeg が作った GIF の全フレームが、ffmpeg が展開した画素と一致する")
{
    // tests/data の .rgba は、同じ GIF を ffmpeg -f rawvideo -pix_fmt rgba で展開したもの
    checkMatchesReference ("ffmpeg_testsrc.gif", "ffmpeg_testsrc.rgba", 6);
}

TEST_CASE ("辞書が満杯になる (符号が 12 ビットに達する) GIF も、ffmpeg が展開した画素と一致する")
{
    checkMatchesReference ("ffmpeg_dither.gif", "ffmpeg_dither.rgba", 3);
}

TEST_CASE ("ほかの符号化器が作った 1 × 1 の透明な GIF を読める")
{
    // よく使われる 1 × 1 の透明な GIF89a (43 バイト)
    const Bytes gif{0x47, 0x49, 0x46, 0x38, 0x39, 0x61, 0x01, 0x00, 0x01, 0x00, 0x80, 0x00, 0x00, 0xff, 0xff,
                    0xff, 0x00, 0x00, 0x00, 0x21, 0xf9, 0x04, 0x01, 0x00, 0x00, 0x00, 0x00, 0x2c, 0x00, 0x00,
                    0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x02, 0x02, 0x44, 0x01, 0x00, 0x3b};
    const auto result = decode (gif);
    REQUIRE (result.error == GifError::none);
    REQUIRE (result.animation.frames.size() == 1);
    CHECK (pixel (result.animation, 0, 0, 0) == clear);
}

TEST_CASE ("フレームごとの表示時間をミリ秒で返し、0.01 秒以下は 0.1 秒にする")
{
    const std::vector<int> px (4, 1);
    const auto gif =
        makeGif (2, 2, {{0, 0, 2, 2, px, 5}, {0, 0, 2, 2, px, 0}, {0, 0, 2, 2, px, 1}, {0, 0, 2, 2, px, 2}});
    const auto result = decode (gif);
    REQUIRE (result.error == GifError::none);
    CHECK (result.animation.delaysMs == std::vector<int>{50, 100, 100, 20});
}

TEST_CASE ("一部だけのフレームは前のフレームに重ね、透明の色番号の画素は下を残す")
{
    TestFrame base{0, 0, 2, 2, {1, 1, 1, 1}};
    TestFrame patch{1, 0, 1, 2, {2, 3}};
    TestFrame holey{0, 0, 2, 2, {0, 3, 3, 3}};
    holey.transparent = 3;

    const auto result = decode (makeGif (2, 2, {base, patch, holey}));
    REQUIRE (result.error == GifError::none);
    const auto& a = result.animation;
    REQUIRE (a.frames.size() == 3);

    CHECK (pixel (a, 1, 0, 0) == red);
    CHECK (pixel (a, 1, 1, 0) == green);
    CHECK (pixel (a, 1, 1, 1) == blue);

    CHECK (pixel (a, 2, 0, 0) == black);
    CHECK (pixel (a, 2, 1, 0) == green);
    CHECK (pixel (a, 2, 0, 1) == red);
}

TEST_CASE ("後始末 2 は、そのフレームの範囲を次のフレームの前に透明に戻す")
{
    TestFrame base{0, 0, 2, 1, {1, 1}};
    TestFrame temporary{1, 0, 1, 1, {2}};
    temporary.disposal = 2;
    TestFrame nothing{0, 0, 1, 1, {3}};
    nothing.transparent = 3;

    const auto result = decode (makeGif (2, 1, {base, temporary, nothing}));
    REQUIRE (result.error == GifError::none);
    const auto& a = result.animation;
    CHECK (pixel (a, 1, 1, 0) == green);
    CHECK (pixel (a, 2, 0, 0) == red);
    CHECK (pixel (a, 2, 1, 0) == clear);
}

TEST_CASE ("後始末 3 は、そのフレームを描く前の状態に戻す")
{
    TestFrame base{0, 0, 2, 1, {1, 1}};
    TestFrame temporary{0, 0, 2, 1, {2, 2}};
    temporary.disposal = 3;
    TestFrame nothing{0, 0, 1, 1, {3}};
    nothing.transparent = 3;

    const auto result = decode (makeGif (2, 1, {base, temporary, nothing}));
    REQUIRE (result.error == GifError::none);
    const auto& a = result.animation;
    CHECK (pixel (a, 1, 0, 0) == green);
    CHECK (pixel (a, 2, 0, 0) == red);
    CHECK (pixel (a, 2, 1, 0) == red);
}

TEST_CASE ("インターレースの GIF を正しい行の順に戻す")
{
    std::vector<int> rows;
    for (int y = 0; y < 10; ++y)
        rows.push_back (y % 4);
    TestFrame f{0, 0, 1, 10, rows};
    f.interlaced = true;

    const auto result = decode (makeGif (1, 10, {f}));
    REQUIRE (result.error == GifError::none);
    const Rgba colours[] = {black, red, green, blue};
    for (int y = 0; y < 10; ++y)
    {
        INFO ("row " << y);
        CHECK (pixel (result.animation, 0, 0, y) == colours[y % 4]);
    }
}

TEST_CASE ("画面からはみ出すフレームは、はみ出した部分を描かない")
{
    TestFrame f{1, 1, 2, 2, {1, 2, 3, 1}};
    const auto result = decode (makeGif (2, 2, {f}));
    REQUIRE (result.error == GifError::none);
    CHECK (pixel (result.animation, 0, 0, 0) == clear);
    CHECK (pixel (result.animation, 0, 1, 1) == red);
}

TEST_CASE ("展開後の合計が上限を超えたら tooLarge を返す")
{
    const std::vector<int> px (4, 1);
    const auto gif = makeGif (2, 2, {{0, 0, 2, 2, px}, {0, 0, 2, 2, px}, {0, 0, 2, 2, px}});
    // 1 フレーム 2 × 2 × 4 = 16 バイト。3 フレーム目を展開するときは、色番号の 4 バイトも数える
    CHECK (decode (gif, 52).error == GifError::none);
    CHECK (decode (gif, 51).error == GifError::tooLarge);
    CHECK (decode (gif, 15).error == GifError::tooLarge);
}

TEST_CASE ("GIF でないものは notGif、フレームが 1 つも無いものは corrupt を返す")
{
    const Bytes png{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a, 0, 0, 0, 0, 0, 0};
    CHECK (decode (png).error == GifError::notGif);
    CHECK (decode (Bytes{}).error == GifError::notGif);

    auto noFrames = makeGif (2, 2, {});
    CHECK (decode (noFrames).error == GifError::corrupt);

    Bytes zeroSize{'G', 'I', 'F', '8', '9', 'a', 0, 0, 0, 0, 0, 0, 0, 0x3B};
    CHECK (decode (zeroSize).error == GifError::corrupt);
}

TEST_CASE ("途中で切れた GIF は、読めたフレームまでを返す")
{
    const std::vector<int> px (4, 2);
    auto gif = makeGif (2, 2, {{0, 0, 2, 2, px}, {0, 0, 2, 2, px}});
    // 2 つ目のフレームの画像ブロックの途中で切る
    gif.resize (gif.size() - 6);
    const auto result = decode (gif);
    REQUIRE (result.error == GifError::none);
    CHECK (result.animation.frames.size() >= 1);
    CHECK (pixel (result.animation, 0, 0, 0) == green);
}

TEST_CASE ("画面より大きなフレームは、その大きさも上限に数える (小さなファイルで巨大な領域を取らせない)")
{
    // 画面は 1 × 1 だが、フレームの見出しは 60000 × 60000 (色番号だけで 3.6 GB)
    TestFrame huge{0, 0, 60000, 60000, {1}};
    const auto gif = makeGif (1, 1, {huge});
    CHECK (decode (gif).error == GifError::tooLarge);
}

TEST_CASE ("shouldStop が true を返したら cancelled で抜ける")
{
    const std::vector<int> px (4, 1);
    const auto gif = makeGif (2, 2, {{0, 0, 2, 2, px}, {0, 0, 2, 2, px}});
    int calls = 0;
    const auto result =
        decodeGif (gif.data(), gif.size(), beatgif::defaultMaxDecodedBytes, [&calls] { return ++calls >= 2; });
    CHECK (result.error == GifError::cancelled);
    CHECK (result.animation.frames.empty());
}

TEST_CASE ("色番号が足りない (途中で切れた) フレームは、展開できた画素だけを描き、残りは前の絵を残す")
{
    TestFrame base{0, 0, 4, 1, {1, 1, 1, 1}};
    // 4 画素のフレームだが、色番号は 2 つで終わる
    TestFrame shortFrame{0, 0, 4, 1, {2, 2}};
    const auto result = decode (makeGif (4, 1, {base, shortFrame}));
    REQUIRE (result.error == GifError::none);
    const auto& a = result.animation;
    REQUIRE (a.frames.size() == 2);
    CHECK (pixel (a, 1, 0, 0) == green);
    CHECK (pixel (a, 1, 1, 0) == green);
    CHECK (pixel (a, 1, 2, 0) == red);
    CHECK (pixel (a, 1, 3, 0) == red);
}
