#pragma once

#include <algorithm>
#include <vector>

namespace sora::dsp
{

/**
    リングバッファの遅延線。メモリは prepare でだけ確保する (オーディオスレッドでは確保しない)。
    read(d) は、最後に push した値を d = 0 として、d サンプル前の値を線形補間で返す
*/
class DelayLine
{
public:
    void prepare (int maxDelaySamples)
    {
        size = std::max (4, maxDelaySamples + 4);
        buffer.assign (static_cast<size_t> (size), 0.0f);
        writeIndex = 0;
    }

    void reset() noexcept
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        writeIndex = 0;
    }

    /** 読める遅延の最大 (サンプル) */
    int capacity() const noexcept { return size - 3; }

    void push (float x) noexcept
    {
        buffer[static_cast<size_t> (writeIndex)] = x;
        if (++writeIndex == size)
            writeIndex = 0;
    }

    float read (float delay) const noexcept
    {
        delay = std::clamp (delay, 0.0f, static_cast<float> (capacity()));
        const int whole = static_cast<int> (delay);
        const float frac = delay - static_cast<float> (whole);
        int a = writeIndex - 1 - whole;
        if (a < 0)
            a += size;
        int b = a - 1;
        if (b < 0)
            b += size;
        const float va = buffer[static_cast<size_t> (a)];
        return va + frac * (buffer[static_cast<size_t> (b)] - va);
    }

    float readInt (int delay) const noexcept
    {
        delay = std::clamp (delay, 0, capacity());
        int a = writeIndex - 1 - delay;
        if (a < 0)
            a += size;
        return buffer[static_cast<size_t> (a)];
    }

private:
    std::vector<float> buffer;
    int size = 4;
    int writeIndex = 0;
};

/** シュレーダーのオールパス (振幅を変えずに、音を時間方向へ散らす) */
class Allpass
{
public:
    void prepare (int maxDelaySamples) { line.prepare (maxDelaySamples); }
    void reset() noexcept { line.reset(); }
    void setDelay (int samples) noexcept { delay = std::clamp (samples, 1, line.capacity()); }

    float process (float x, float g) noexcept
    {
        const float d = line.readInt (delay - 1);
        const float v = x + g * d;
        line.push (v);
        return d - g * v;
    }

private:
    DelayLine line;
    int delay = 1;
};

} // namespace sora::dsp
