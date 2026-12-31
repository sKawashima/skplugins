#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "BeatLoop.h"

using beatgif::BarPosition;
using beatgif::barPositionFromSongStart;
using beatgif::chooseLoopLength;
using beatgif::FrameSchedule;
using beatgif::loopLengthChoices;
using beatgif::loopPhase;
using beatgif::Meter;
using Catch::Approx;

namespace
{
const Meter fourFour{4, 4};
const Meter threeFour{3, 4};
const Meter sixEight{6, 8};
} // namespace

TEST_CASE ("1 周の長さの候補は、1 拍・半小節 (偶数拍のときだけ)・1/2/4 小節")
{
    CHECK (loopLengthChoices (fourFour) == std::vector<double>{1, 2, 4, 8, 16});
    CHECK (loopLengthChoices (threeFour) == std::vector<double>{1, 3, 6, 12});
    // 6/8 は付点 4 分 (1.5) が 1 拍。半小節は 1 拍と同じなので 1 つにまとめる
    CHECK (loopLengthChoices (sixEight) == std::vector<double>{1.5, 3, 6, 12});
    CHECK (loopLengthChoices (Meter{2, 2}) == std::vector<double>{2, 4, 8, 16});
    CHECK (loopLengthChoices (Meter{7, 8}) == std::vector<double>{0.5, 3.5, 7, 14});
}

TEST_CASE ("不正な拍子は 4/4 として扱う")
{
    const auto m = beatgif::sanitizeMeter (Meter{3, 5});
    CHECK (m.numerator == 4);
    CHECK (m.denominator == 4);
    CHECK (beatgif::sanitizeMeter (Meter{0, 4}).numerator == 4);
    CHECK (beatgif::sanitizeMeter (Meter{5, 8}).numerator == 5);
}

TEST_CASE ("4/4 では、元の再生時間が今の BPM で何拍かに最も近い 1/2/4/8/16 拍にする")
{
    // 120 BPM は 1 拍 0.5 秒
    CHECK (chooseLoopLength (0.5, 120.0, fourFour) == 1);
    CHECK (chooseLoopLength (1.0, 120.0, fourFour) == 2);
    CHECK (chooseLoopLength (2.0, 120.0, fourFour) == 4);
    CHECK (chooseLoopLength (4.0, 120.0, fourFour) == 8);
    CHECK (chooseLoopLength (8.0, 120.0, fourFour) == 16);
    // 同じ GIF でも、BPM が倍なら拍数も倍
    CHECK (chooseLoopLength (1.0, 240.0, fourFour) == 4);
}

TEST_CASE ("近さは比で測る (3 拍は 2 拍より 4 拍に近い)")
{
    CHECK (chooseLoopLength (1.5, 120.0, fourFour) == 4); // 3 拍
    CHECK (chooseLoopLength (1.4, 120.0, fourFour) == 2); // 2.8 拍
}

TEST_CASE ("3/4 では 1/3/6/12 拍から選ぶ")
{
    CHECK (chooseLoopLength (1.5, 120.0, threeFour) == 3); // 3 拍
    CHECK (chooseLoopLength (2.0, 120.0, threeFour) == 3); // 4 拍は 3 拍に近い
    CHECK (chooseLoopLength (3.0, 120.0, threeFour) == 6); // 6 拍
    CHECK (chooseLoopLength (0.6, 120.0, threeFour) == 1); // 1.2 拍
}

TEST_CASE ("長さは候補の範囲に収める")
{
    CHECK (chooseLoopLength (0.01, 120.0, fourFour) == 1);
    CHECK (chooseLoopLength (600.0, 120.0, fourFour) == 16);
    CHECK (chooseLoopLength (0.0, 120.0, fourFour) == 1);
    CHECK (chooseLoopLength (1.0, 0.0, fourFour) == 1);
}

TEST_CASE ("曲の先頭から数えるときの 1 周の位置 (4/4)")
{
    const auto at = [] (double ppq, double length)
    { return loopPhase (barPositionFromSongStart (ppq, fourFour), fourFour, length); };
    CHECK (at (0.0, 4) == Approx (0.0));
    CHECK (at (1.0, 4) == Approx (0.25));
    CHECK (at (4.0, 4) == Approx (0.0));
    CHECK (at (9.0, 8) == Approx (0.125));
    CHECK (at (-1.0, 4) == Approx (0.75));
}

TEST_CASE ("3/4 で 1 小節より短い 1 周は、小節の頭で先頭に戻る")
{
    // 2 小節目は ppq 3 から
    const BarPosition bar2{3.5, 3.0, 1};
    CHECK (loopPhase (bar2, threeFour, 3.0) == Approx (0.5 / 3.0));
    CHECK (loopPhase (bar2, threeFour, 1.0) == Approx (0.5));
}

TEST_CASE ("2 小節以上の 1 周は、小節の番号で揃える")
{
    // 3/4 の 6 拍 (2 小節) の 1 周: 偶数番目の小節で頭
    CHECK (loopPhase (BarPosition{6.0, 6.0, 2}, threeFour, 6.0) == Approx (0.0));
    CHECK (loopPhase (BarPosition{4.5, 3.0, 1}, threeFour, 6.0) == Approx (4.5 / 6.0));
}

TEST_CASE ("拍子が変わっても、変わった小節の頭で 1 周の頭に揃う")
{
    // 4/4 で 2 小節 (ppq 8) のあと 3/4 に変わった。3 小節目 (番号 2) の頭は ppq 8
    const BarPosition afterChange{8.0, 8.0, 2};
    CHECK (loopPhase (afterChange, threeFour, 3.0) == Approx (0.0));
    CHECK (loopPhase (afterChange, threeFour, 6.0) == Approx (0.0));
    CHECK (loopPhase (BarPosition{9.5, 8.0, 2}, threeFour, 3.0) == Approx (0.5));
}

TEST_CASE ("フレームの切り替わりは、元の表示時間の比率を保つ")
{
    // 100 ms / 300 ms の 2 フレーム → 1 周の 1/4 で切り替わる
    const FrameSchedule schedule ({100, 300});
    CHECK (schedule.numFrames() == 2);
    CHECK (schedule.totalSeconds() == Approx (0.4));
    CHECK (schedule.frameAt (0.0) == 0);
    CHECK (schedule.frameAt (0.2499) == 0);
    CHECK (schedule.frameAt (0.25) == 1);
    CHECK (schedule.frameAt (0.9999) == 1);
}

TEST_CASE ("フレームが無い・1 枚だけのときは 0 番を返す")
{
    CHECK (FrameSchedule().frameAt (0.5) == 0);
    CHECK (FrameSchedule ({100}).frameAt (0.7) == 0);
}

TEST_CASE ("小節の番号を渡さない DAW でも、拍子が変わった後の小節の番号を数え続ける")
{
    beatgif::BarCounter counter;
    // 4/4 で 2 小節 (ppq 0〜8)、そのあと 3/4
    CHECK (counter.update (0.0, 0.0, fourFour) == 0);
    CHECK (counter.update (2.0, 0.0, fourFour) == 0);
    CHECK (counter.update (4.1, 4.0, fourFour) == 1);
    CHECK (counter.update (8.0, 8.0, threeFour) == 2); // 曲の先頭から 3/4 なら 8/3 ≈ 3 になるところ
    CHECK (counter.update (11.0, 11.0, threeFour) == 3);

    // 変わった小節の頭で、2 小節 (6 拍) の 1 周も頭に揃う
    CHECK (loopPhase (BarPosition{8.0, 8.0, 2}, threeFour, 6.0) == Approx (0.0));
}

TEST_CASE ("再生位置が戻ったり飛んだりしたら、小節の番号を数え直す")
{
    beatgif::BarCounter counter;
    CHECK (counter.update (0.0, 0.0, fourFour) == 0);
    CHECK (counter.update (4.0, 4.0, fourFour) == 1);
    // 先頭に戻る (DAW のループ)
    CHECK (counter.update (0.0, 0.0, fourFour) == 0);
    // 先へ飛ぶ
    CHECK (counter.update (40.5, 40.0, fourFour) == 10);
    // 止まったまま (同じ位置) なら変わらない
    CHECK (counter.update (40.5, 40.0, fourFour) == 10);
}
