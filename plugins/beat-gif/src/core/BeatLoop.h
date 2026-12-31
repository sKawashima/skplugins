#pragma once

// DAW の再生位置 (拍) から、GIF の何フレーム目を出すかを決める。JUCE に依存しない

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace beatgif
{

// 長さはすべて 4 分音符を 1 とする単位 (DAW の ppq と同じ) で表す

// 拍子。DAW が渡さないときは 4/4 として扱う (Issue #7)
struct Meter
{
    int numerator = 4;
    int denominator = 4;
};

// 分母が 2 のべき乗でない・範囲外の拍子は 4/4 に戻す
inline Meter sanitizeMeter (Meter meter)
{
    const bool denominatorOk =
        meter.denominator >= 1 && meter.denominator <= 64 && (meter.denominator & (meter.denominator - 1)) == 0;
    if (!denominatorOk || meter.numerator < 1 || meter.numerator > 64)
        return {};
    return meter;
}

// 1 小節の長さ
inline double barLength (Meter meter)
{
    return meter.numerator * 4.0 / meter.denominator;
}

// 1 拍の長さ。6/8・9/8・12/8 などの複合拍子は付点 4 分を 1 拍とする
inline double beatLength (Meter meter)
{
    if (meter.denominator == 8 && meter.numerator >= 6 && meter.numerator % 3 == 0)
        return 1.5;
    return 4.0 / meter.denominator;
}

// GIF の 1 周の長さの候補: 1 拍・半小節 (小節が偶数拍のときだけ)・1/2/4 小節。短い順で重なりは無い。
// 4/4 は 1/2/4/8/16 拍、3/4 は 1/3/6/12 拍になる (Issue #7)
inline std::vector<double> loopLengthChoices (Meter meter)
{
    const double bar = barLength (meter);
    const double beat = beatLength (meter);
    const auto beatsPerBar = static_cast<long> (std::lround (bar / beat));

    std::vector<double> choices;
    const auto add = [&choices] (double length)
    {
        if (choices.empty() || length > choices.back() + 1.0e-9)
            choices.push_back (length);
    };
    add (std::min (beat, bar));
    if (beatsPerBar % 2 == 0)
        add (bar / 2.0);
    add (bar);
    add (bar * 2.0);
    add (bar * 4.0);
    return choices;
}

// GIF の 1 周の拍数を決めるときの基準のテンポ (Issue #25)
inline constexpr double referenceBpm = 120.0;

// GIF の元の再生時間 (秒) が基準のテンポ (120 BPM) で何拍分かを求め、候補のうち最も近い長さを返す。
// 今の BPM は使わない。拍数がテンポで切り替わらないので、GIF の速さは BPM にそのまま比例する (Issue #25)。
// 近さは比 (対数) で測る。3 拍は 2 拍と 4 拍のちょうど間ではなく、4 拍に近い (log2 で 1.58)
inline double chooseLoopLength (double totalSeconds, Meter meter)
{
    const auto choices = loopLengthChoices (meter);
    const double length = totalSeconds * referenceBpm / 60.0;
    if (!(length > 0.0) || !std::isfinite (length))
        return choices.front();

    const double target = std::log2 (length);
    double best = choices.front();
    double bestDistance = std::abs (target - std::log2 (best));
    for (const double choice : choices)
    {
        const double distance = std::abs (target - std::log2 (choice));
        if (distance < bestDistance)
        {
            best = choice;
            bestDistance = distance;
        }
    }
    return best;
}

// 再生位置を、小節の頭と小節の番号で表したもの
struct BarPosition
{
    double ppq = 0.0;          // 今の位置
    double lastBarStart = 0.0; // 今いる小節の頭の位置
    std::int64_t barIndex = 0; // 曲の先頭から数えた小節の番号 (0 から)
};

// DAW が小節の位置を渡さないとき: 拍子が曲の先頭から変わらないものとして数える
inline BarPosition barPositionFromSongStart (double ppq, Meter meter)
{
    const double bar = barLength (meter);
    const double index = std::floor (ppq / bar);
    return {ppq, index * bar, static_cast<std::int64_t> (index)};
}

// DAW が小節の番号を渡さないとき (JUCE の VST3・AU のラッパーは渡さない) に、小節の頭が進むのを数えて
// 番号を出す。オーディオスレッドから呼ぶ (確保もロックもしない)。
// 再生位置が戻った・1 小節より大きく飛んだときは、拍子が曲の先頭から変わらないものとして数え直す
class BarCounter
{
public:
    std::int64_t update (double ppq, double lastBarStart, Meter meter)
    {
        constexpr double eps = 1.0e-6;
        const double bar = barLength (meter);
        const bool continuous = started && ppq >= previousPpq - eps && lastBarStart >= previousBarStart - eps &&
                                lastBarStart - previousBarStart <= previousBarLength * 1.5 + eps;
        if (!continuous)
            index = static_cast<std::int64_t> (std::llround (lastBarStart / bar));
        else if (lastBarStart > previousBarStart + eps)
            ++index; // 1 小節進んだ (その小節が前の拍子でも、変わった後の拍子でも 1 つ)

        started = true;
        previousPpq = ppq;
        previousBarStart = lastBarStart;
        previousBarLength = bar;
        return index;
    }

private:
    bool started = false;
    double previousPpq = 0.0;
    double previousBarStart = 0.0;
    double previousBarLength = 4.0;
    std::int64_t index = 0;
};

// 長さ loopLength の 1 周のどこにいるか (0 以上 1 未満)。1 周の頭は必ず小節の頭に来る。
// 小節より短い 1 周は小節の頭からかぞえ、小節より長い 1 周は小節の番号で揃える
inline double loopPhase (const BarPosition& position, Meter meter, double loopLength)
{
    if (!(loopLength > 0.0) || !std::isfinite (position.ppq) || !std::isfinite (position.lastBarStart))
        return 0.0;

    const auto wrap = [loopLength] (double value)
    {
        double r = std::fmod (value, loopLength);
        if (r < 0.0)
            r += loopLength;
        return r;
    };

    const double inBar = std::max (0.0, position.ppq - position.lastBarStart);
    const double barsPart = wrap (static_cast<double> (position.barIndex) * barLength (meter));
    const double phase = wrap (barsPart + inBar) / loopLength;
    return phase >= 1.0 ? 0.0 : phase;
}

// フレームごとの表示時間の比率を保ったまま、1 周 (0〜1) のどこで何フレーム目を出すかを引く
class FrameSchedule
{
public:
    FrameSchedule() = default;

    explicit FrameSchedule (const std::vector<int>& delaysMs)
    {
        double total = 0.0;
        ends.reserve (delaysMs.size());
        for (const int delay : delaysMs)
        {
            total += std::max (delay, 0);
            ends.push_back (total);
        }
        totalMs = total;
        if (totalMs > 0.0)
            for (auto& end : ends)
                end /= totalMs;
    }

    int numFrames() const { return static_cast<int> (ends.size()); }
    double totalSeconds() const { return totalMs / 1000.0; }

    // phase (0 以上 1 未満) に出すフレームの番号
    int frameAt (double phase) const
    {
        if (ends.empty())
            return 0;
        if (totalMs <= 0.0)
            return 0;
        const auto it = std::upper_bound (ends.begin(), ends.end(), phase);
        return std::min (static_cast<int> (it - ends.begin()), numFrames() - 1);
    }

private:
    std::vector<double> ends; // 各フレームが終わる位置 (1 周を 1 とする)
    double totalMs = 0.0;
};

} // namespace beatgif
