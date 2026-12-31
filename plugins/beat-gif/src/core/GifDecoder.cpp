#include "GifDecoder.h"

#include <algorithm>
#include <array>
#include <cstring>

// GIF の仕様: https://www.w3.org/Graphics/GIF/spec-gif89a.txt

namespace beatgif
{
namespace
{

class Reader
{
public:
    Reader (const std::uint8_t* d, std::size_t s) : data (d), size (s) {}

    bool has (std::size_t n) const { return size - pos >= n; }
    bool atEnd() const { return pos >= size; }

    std::uint8_t u8() { return has (1) ? data[pos++] : 0; }

    int u16()
    {
        const int lo = u8();
        const int hi = u8();
        return lo | (hi << 8);
    }

    void skip (std::size_t n) { pos = has (n) ? pos + n : size; }

    const std::uint8_t* current() const { return data + pos; }

    // サブブロック (長さ 1 バイト + 中身) の並びを、長さ 0 のブロックまで読み飛ばす
    void skipSubBlocks()
    {
        while (!atEnd())
        {
            const auto length = u8();
            if (length == 0)
                return;
            skip (length);
        }
    }

    // サブブロックの中身をつなげて out に入れる
    void readSubBlocks (std::vector<std::uint8_t>& out)
    {
        while (!atEnd())
        {
            const auto length = u8();
            if (length == 0)
                return;
            const auto n = std::min<std::size_t> (length, size - pos);
            out.insert (out.end(), data + pos, data + pos + n);
            pos += n;
        }
    }

private:
    const std::uint8_t* data;
    std::size_t size;
    std::size_t pos = 0;
};

struct Rgb
{
    std::uint8_t r = 0, g = 0, b = 0;
};

using Palette = std::vector<Rgb>;

Palette readPalette (Reader& in, int entries)
{
    Palette palette (static_cast<std::size_t> (entries));
    for (auto& c : palette)
    {
        c.r = in.u8();
        c.g = in.u8();
        c.b = in.u8();
    }
    return palette;
}

// LZW で圧縮された色番号の列を展開する。out には pixelCount 個まで書き、書けた数を written に入れる。
// 壊れたデータに当たったら、そこまでで止める (読めた分は残す)
// shouldStop が true を返したら false を返す
bool decodeLzw (const std::vector<std::uint8_t>& data, int minCodeSize, std::size_t pixelCount,
                std::vector<std::uint8_t>& out, std::size_t& written, const std::function<bool()>& shouldStop)
{
    out.assign (pixelCount, 0);
    written = 0;

    if (minCodeSize < 1 || minCodeSize > 11)
        return true;

    constexpr int maxCodes = 4096;

    struct Entry
    {
        std::uint16_t prefix;
        std::uint16_t length;
        std::uint8_t suffix;
        std::uint8_t first;
    };

    std::array<Entry, maxCodes> table{};
    const int clearCode = 1 << minCodeSize;
    const int endCode = clearCode + 1;

    for (int i = 0; i < clearCode; ++i)
        table[static_cast<std::size_t> (i)] = {0, 1, static_cast<std::uint8_t> (i), static_cast<std::uint8_t> (i)};

    int codeSize = minCodeSize + 1;
    int nextCode = clearCode + 2;
    int previous = -1;

    std::size_t bitPos = 0;
    const std::size_t totalBits = data.size() * 8;

    const auto readCode = [&]() -> int
    {
        if (bitPos + static_cast<std::size_t> (codeSize) > totalBits)
            return -1;
        int code = 0;
        for (int i = 0; i < codeSize; ++i, ++bitPos)
            code |= ((data[bitPos >> 3] >> (bitPos & 7)) & 1) << i;
        return code;
    };

    // 符号 code の文字列を out の続きに書く。文字列は末尾から辿るので、後ろから埋める
    const auto emit = [&] (int code)
    {
        const auto length = static_cast<std::size_t> (table[static_cast<std::size_t> (code)].length);
        const auto end = std::min (written + length, pixelCount);
        for (std::size_t i = written + length; i > written; --i)
        {
            const auto& entry = table[static_cast<std::size_t> (code)];
            if (i - 1 < end)
                out[i - 1] = entry.suffix;
            code = entry.prefix;
        }
        written = end;
    };

    std::size_t codesSinceCheck = 0;
    while (written < pixelCount)
    {
        if (++codesSinceCheck == 65536)
        {
            codesSinceCheck = 0;
            if (shouldStop && shouldStop())
                return false;
        }

        const int code = readCode();
        if (code < 0 || code == endCode)
            return true;

        if (code == clearCode)
        {
            codeSize = minCodeSize + 1;
            nextCode = clearCode + 2;
            previous = -1;
            continue;
        }

        if (previous < 0)
        {
            if (code >= clearCode)
                return true;
            emit (code);
            previous = code;
            continue;
        }

        const bool known = code < clearCode || (code > endCode && code < nextCode);
        if (!known && code != nextCode)
            return true;

        if (nextCode < maxCodes)
        {
            const auto& prev = table[static_cast<std::size_t> (previous)];
            // 未知の符号 (KwKwK の形) は、直前の文字列 + その先頭の文字
            const auto firstOfNew = known ? table[static_cast<std::size_t> (code)].first : prev.first;
            table[static_cast<std::size_t> (nextCode)] = {static_cast<std::uint16_t> (previous),
                                                          static_cast<std::uint16_t> (prev.length + 1), firstOfNew,
                                                          prev.first};
            ++nextCode;
            if (nextCode == (1 << codeSize) && codeSize < 12)
                ++codeSize;
        }
        else if (!known)
        {
            return true;
        }

        emit (code);
        previous = code;
    }
    return true;
}

struct GraphicControl
{
    int disposal = 0;
    int delayCs = 0;
    int transparentIndex = -1;
};

int delayToMs (int delayCs)
{
    // 0.01 秒以下はブラウザと同じく 0.1 秒として扱う (Issue #7)
    return delayCs <= 1 ? 100 : delayCs * 10;
}

} // namespace

GifDecodeResult decodeGif (const std::uint8_t* data, std::size_t size, std::size_t maxDecodedBytes,
                           const std::function<bool()>& shouldStop)
{
    GifDecodeResult result;
    Reader in (data, size);

    if (!in.has (13) || (std::memcmp (data, "GIF87a", 6) != 0 && std::memcmp (data, "GIF89a", 6) != 0))
    {
        result.error = GifError::notGif;
        return result;
    }
    in.skip (6);

    const int width = in.u16();
    const int height = in.u16();
    const auto screenFlags = in.u8();
    in.skip (2); // 背景色の番号と画素の縦横比。背景は透明として扱う (ブラウザと同じ)

    if (width <= 0 || height <= 0)
    {
        result.error = GifError::corrupt;
        return result;
    }

    const auto frameBytes = static_cast<std::size_t> (width) * static_cast<std::size_t> (height) * 4;
    if (frameBytes > maxDecodedBytes)
    {
        result.error = GifError::tooLarge;
        return result;
    }

    Palette globalPalette;
    if ((screenFlags & 0x80) != 0)
        globalPalette = readPalette (in, 2 << (screenFlags & 7));

    auto& animation = result.animation;
    animation.width = width;
    animation.height = height;

    std::vector<std::uint8_t> canvas (frameBytes, 0);
    std::vector<std::uint8_t> saved;
    std::vector<std::uint8_t> indices;
    std::vector<std::uint8_t> lzwData;
    GraphicControl control;

    // 直前のフレームの後始末 (disposal) に使う
    int previousDisposal = 0;
    int prevLeft = 0, prevTop = 0, prevRight = 0, prevBottom = 0;

    while (!in.atEnd())
    {
        const auto block = in.u8();

        if (block == 0x3B) // 終わり
            break;

        if (block == 0x21) // 拡張ブロック
        {
            const auto label = in.u8();
            if (label == 0xF9 && in.has (6) && in.current()[0] >= 4)
            {
                in.skip (1);
                const auto flags = in.u8();
                control.disposal = (flags >> 2) & 7;
                control.delayCs = in.u16();
                const auto transparent = in.u8();
                control.transparentIndex = (flags & 1) != 0 ? transparent : -1;
            }
            in.skipSubBlocks();
            continue;
        }

        if (block != 0x2C) // 画像でもない。壊れている
            break;

        if (!in.has (9))
            break;

        const int left = in.u16();
        const int top = in.u16();
        const int frameWidth = in.u16();
        const int frameHeight = in.u16();
        const auto imageFlags = in.u8();

        const auto& palette = (imageFlags & 0x80) != 0 ? readPalette (in, 2 << (imageFlags & 7)) : globalPalette;
        const bool interlaced = (imageFlags & 0x40) != 0;
        const int minCodeSize = in.u8();

        lzwData.clear();
        in.readSubBlocks (lzwData);

        if (shouldStop && shouldStop())
        {
            result = {};
            result.error = GifError::cancelled;
            return result;
        }

        // 色番号の領域はフレームの大きさ (画面より大きくできる) で取るので、それも上限に数える
        const auto pixelCount = static_cast<std::size_t> (frameWidth) * static_cast<std::size_t> (frameHeight);
        if ((animation.frames.size() + 1) * frameBytes + pixelCount > maxDecodedBytes)
        {
            result = {};
            result.error = GifError::tooLarge;
            return result;
        }

        // 直前のフレームの後始末
        if (previousDisposal == 2)
        {
            for (int y = prevTop; y < prevBottom; ++y)
                std::fill_n (canvas.begin() + (static_cast<std::ptrdiff_t> (y) * width + prevLeft) * 4,
                             (prevRight - prevLeft) * 4, std::uint8_t{0});
        }
        else if (previousDisposal == 3 && !saved.empty())
        {
            canvas = saved;
        }

        if (control.disposal == 3)
            saved = canvas;

        std::size_t decodedCount = 0;
        if (!decodeLzw (lzwData, minCodeSize, pixelCount, indices, decodedCount, shouldStop))
        {
            result = {};
            result.error = GifError::cancelled;
            return result;
        }

        // 画面からはみ出す部分は描かない
        const int right = std::min (width, left + frameWidth);
        const int bottom = std::min (height, top + frameHeight);

        // インターレースの行の順: 8 行ごと (0 から)、8 行ごと (4 から)、4 行ごと (2 から)、2 行ごと (1 から)
        static constexpr int passStart[] = {0, 4, 2, 1};
        static constexpr int passStep[] = {8, 8, 4, 2};
        int pass = 0;
        int row = 0;

        for (int i = 0; i < frameHeight; ++i)
        {
            int y = i;
            if (interlaced)
            {
                while (pass < 4 && row >= frameHeight)
                {
                    ++pass;
                    row = pass < 4 ? passStart[pass] : 0;
                }
                y = row;
                row += passStep[std::min (pass, 3)];
            }

            const int canvasY = top + y;
            if (canvasY >= bottom)
                continue;

            // 展開できなかった画素 (途中で切れた・壊れたデータの先) は、ブラウザと同じく描かずに前の絵を残す
            const auto rowStart = static_cast<std::size_t> (i) * static_cast<std::size_t> (frameWidth);
            if (rowStart >= decodedCount)
                continue;
            const auto decodedInRow = std::min (static_cast<std::size_t> (frameWidth), decodedCount - rowStart);
            const int rowRight = std::min (right, left + static_cast<int> (decodedInRow));
            const auto* src = indices.data() + rowStart;
            for (int x = left; x < rowRight; ++x)
            {
                const int index = src[x - left];
                if (index == control.transparentIndex || index >= static_cast<int> (palette.size()))
                    continue;
                const auto& c = palette[static_cast<std::size_t> (index)];
                auto* dst = canvas.data() + (static_cast<std::size_t> (canvasY) * static_cast<std::size_t> (width) +
                                             static_cast<std::size_t> (x)) *
                                                4;
                dst[0] = c.r;
                dst[1] = c.g;
                dst[2] = c.b;
                dst[3] = 255;
            }
        }

        animation.frames.push_back (canvas);
        animation.delaysMs.push_back (delayToMs (control.delayCs));

        previousDisposal = control.disposal;
        prevLeft = std::clamp (left, 0, width);
        prevTop = std::clamp (top, 0, height);
        prevRight = std::max (prevLeft, right);
        prevBottom = std::max (prevTop, bottom);
        control = {};
    }

    if (animation.frames.empty())
    {
        result = {};
        result.error = GifError::corrupt;
    }
    return result;
}

} // namespace beatgif
