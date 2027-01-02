#pragma once

#include "GainCurve.h"

#include <atomic>
#include <cstdint>

namespace shime::dsp
{

/**
    Link の持ち上げ量 (dB)。パラメータではなく、プラグインの状態に保存する内部の値 (Issue #36)。
    - Link がオンのあいだは「0 VU の正弦波で沈む量 (referenceReductionDb) + ずらし」。Reduction やモードを動かした分だけ増減する
    - オン → オフ: そのときの持ち上げ量をそのまま残す。オフのあいだは Reduction を動かしても変わらない
    - オフ → オン: 残していた量から始める (ずらしを、持ち上げ量が変わらない値にする)
    どちらの切り替えでも、前後で持ち上げ量 (= 音量) は変わらない。Output と足した合計は ±18 dB を超えてもよい。

    切り替えを反映する (sync) のは、オーディオスレッド (ブロックの頭) とメッセージスレッド (画面・状態の保存) の両方。
    Link の状態と値を 1 つの 8 バイトの atomic にまとめ、compare_exchange で、切り替えを一度だけ反映する。
    オーディオスレッドは、この atomic の Link の状態で持ち上げ量を決めるので、パラメータと食い違った値を使わない
*/
class LinkGain
{
public:
    struct State
    {
        float value = 0.0f; // オンのときはずらし、オフのときは残した持ち上げ量 (dB)
        std::uint32_t on = 1;
    };

    /** パラメータの Link (linkOn) を反映して、今の持ち上げ量 (dB) を返す。確保・ロックをしない */
    float sync (bool linkOn, Mode m, float reduction) noexcept
    {
        State s = state.load (std::memory_order_acquire);
        while ((s.on != 0) != linkOn)
        {
            const float ref = referenceReductionDb (m, reduction);
            const State next{linkOn ? s.value - ref : s.value + ref, linkOn ? 1u : 0u};
            if (state.compare_exchange_weak (s, next, std::memory_order_acq_rel, std::memory_order_acquire))
            {
                s = next;
                break;
            }
        }
        return makeupDb (s, m, reduction);
    }

    static float makeupDb (State s, Mode m, float reduction) noexcept
    {
        return s.on != 0 ? referenceReductionDb (m, reduction) + s.value : s.value;
    }

    State get() const noexcept { return state.load (std::memory_order_acquire); }
    void set (State s) noexcept { state.store (s, std::memory_order_release); }

private:
    std::atomic<State> state{State{}};
    static_assert (std::atomic<State>::is_always_lock_free, "オーディオスレッドで使うので、ロックしない atomic にする");
};

} // namespace shime::dsp
