#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "BeatLoop.h"

using beatgif::chooseLoopBeats;
using beatgif::FrameSchedule;
using beatgif::loopPhase;
using Catch::Approx;

TEST_CASE ("1 周の拍数は、元の再生時間が今の BPM で何拍かに最も近い 1/2/4/8/16 にする")
{
    // 120 BPM は 1 拍 0.5 秒
    CHECK (chooseLoopBeats (0.5, 120.0) == 1);
    CHECK (chooseLoopBeats (1.0, 120.0) == 2);
    CHECK (chooseLoopBeats (2.0, 120.0) == 4);
    CHECK (chooseLoopBeats (4.0, 120.0) == 8);
    CHECK (chooseLoopBeats (8.0, 120.0) == 16);
    // 同じ GIF でも、BPM が倍なら拍数も倍
    CHECK (chooseLoopBeats (1.0, 240.0) == 4);
}

TEST_CASE ("近さは比で測る (3 拍は 2 拍より 4 拍に近い)")
{
    CHECK (chooseLoopBeats (1.5, 120.0) == 4); // 3 拍
    CHECK (chooseLoopBeats (1.4, 120.0) == 2); // 2.8 拍 (log2 で 2 拍の方が近い)
}

TEST_CASE ("拍数は 1〜16 の範囲に収める")
{
    CHECK (chooseLoopBeats (0.01, 120.0) == 1);
    CHECK (chooseLoopBeats (600.0, 120.0) == 16);
    CHECK (chooseLoopBeats (0.0, 120.0) == 1);
    CHECK (chooseLoopBeats (1.0, 0.0) == 1);
}

TEST_CASE ("1 周の位置は ppq を拍数で割った余り。ppq 0 で頭、負の ppq も 0〜1 に収める")
{
    CHECK (loopPhase (0.0, 4) == Approx (0.0));
    CHECK (loopPhase (1.0, 4) == Approx (0.25));
    CHECK (loopPhase (4.0, 4) == Approx (0.0));
    CHECK (loopPhase (9.0, 8) == Approx (0.125));
    CHECK (loopPhase (-1.0, 4) == Approx (0.75));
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
