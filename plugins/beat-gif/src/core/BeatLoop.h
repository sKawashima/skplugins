#pragma once

// DAW の再生位置 (拍) から、GIF の何フレーム目を出すかを決める。JUCE に依存しない

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace beatgif
{

// GIF の 1 周に割り当てる拍数の候補 (Issue #7)
inline constexpr std::array<int, 5> loopBeatChoices{1, 2, 4, 8, 16};

// GIF の元の再生時間 (秒) が、今の BPM で何拍に当たるかを求め、候補のうち最も近いものを返す。
// 近さは比 (対数) で測る。3 拍は 2 拍と 4 拍のちょうど間ではなく、4 拍に近い (log2 で 1.58)
inline int chooseLoopBeats (double totalSeconds, double bpm)
{
    const double beats = totalSeconds * bpm / 60.0;
    if (!(beats > 0.0) || !std::isfinite (beats))
        return loopBeatChoices.front();

    const double target = std::log2 (beats);
    int best = loopBeatChoices.front();
    double bestDistance = std::abs (target - std::log2 (static_cast<double> (best)));
    for (const int choice : loopBeatChoices)
    {
        const double distance = std::abs (target - std::log2 (static_cast<double> (choice)));
        if (distance < bestDistance)
        {
            best = choice;
            bestDistance = distance;
        }
    }
    return best;
}

// 再生位置 ppq (4 分音符を 1 とする拍) が、loopBeats 拍の 1 周のどこにいるか (0 以上 1 未満)。
// ppq 0 で 1 周の頭。4/4 拍子なら、2 のべき乗の拍数の 1 周は小節の頭からはじまる
inline double loopPhase (double ppq, int loopBeats)
{
    if (loopBeats <= 0 || !std::isfinite (ppq))
        return 0.0;
    double phase = std::fmod (ppq, static_cast<double> (loopBeats)) / static_cast<double> (loopBeats);
    if (phase < 0.0)
        phase += 1.0;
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
