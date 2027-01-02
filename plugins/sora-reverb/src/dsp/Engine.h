#pragma once

#include "DelayLine.h"
#include "Fdn.h"
#include "OctaveShifter.h"

#include <skp/dsp/biquad.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace sora::dsp
{

/** 1 ブロックぶんの設定。値はすべて X を上乗せしたあとの、実際に効く値 */
struct EngineSettings
{
    int character = 1;           // param::Character
    int shape = 0;               // param::Shape
    bool freeze = false;
    double predelaySeconds = 0.02;
    float feedback = 0.0f;       // 0〜1
    float size = 0.6f;           // 0〜1
    float decaySeconds = 2.5f;   // 0.1〜20
    float diffusion = 0.7f;      // 0〜1
    float darkness = 0.35f;      // 0〜1
    float motion = 0.2f;         // 0〜1
    float shimmer = 0.0f;        // 0〜1
    float deep = 0.0f;           // 0〜1
    float lowCutHz = 100.0f;     // param::lowCutOffHz 以下なら掛けない
    float highCutHz = 12000.0f;  // param::highCutOffHz 以上なら掛けない
    bool lowCutOn = true;
    bool highCutOn = true;
};

/**
    リバーブの全体 (残響だけを返す。ドライとの混ぜは呼ぶ側):
    入力 → Predelay (Feedback でくり返す。戻りにリミッター) → Deep (1 オクターブ下を足す)
    → 入口の拡散 (Diffusion) → 性格ごとの FDN (Shimmer はループの中) → 形 (Natural / Reverse / Gated) → Low Cut / High Cut
*/
class Engine
{
public:
    /** Predelay の遅延線の長さ (秒)。Sync の上限 24 秒に、少し余裕を足す */
    static constexpr double predelayBufferSeconds = 24.1;

    void prepare (double sr)
    {
        sampleRate = sr;
        limiterRelease = slewFor (0.04, sr);
        envelopeFall = 1.0f - slewFor (0.04, sr);
        gateAttack = slewFor (0.001, sr);
        gateRelease = slewFor (0.0035, sr);
        for (auto& l : predelayLines)
            l.prepare (static_cast<int> (std::ceil (sr * predelayBufferSeconds)));
        for (auto& s : deepShifters)
            s.prepare (sr, 0.5f, 0.09);
        for (auto& ch : inputDiffusers)
            for (auto& a : ch)
                a.prepare (static_cast<int> (sr * 0.02 * maxSizeScale) + 4);
        fdn.prepare (sr);
        // fdn.prepare は部屋を Wide に戻すので、次の update で今の性格を必ず選び直す
        prepared = false;
        predelayStarted = false;
        reset();
    }

    void reset() noexcept
    {
        for (auto& l : predelayLines)
            l.reset();
        for (auto& s : deepShifters)
            s.reset();
        for (auto& ch : inputDiffusers)
            for (auto& a : ch)
                a.reset();
        fdn.reset();
        for (auto& f : lowCutState)
            f.reset();
        for (auto& f : highCutState)
            f.reset();
        limiterGain = 1.0f;
        envelope = 0.0f;
        shapeGain = 0.0f;
        shapeTimer = 0.0;
        shapeOpen = false;
        inputHold = 0.0f;
    }

    /** numSamples: この設定で処理するサンプルの数。Predelay の時間は、このあいだに 1 サンプルごとに目標へ移す */
    void update (const EngineSettings& s, int numSamples) noexcept
    {
        if (s.character != settings.character || ! prepared)
            fdn.setCharacter (s.character);
        prepared = true;
        settings = s;

        // Predelay: 0 のときもくり返しのループが 1 サンプル以上になるようにする。
        // 読み出しの位置が区切りごとに跳ぶとプチッと鳴るので、区切りのあいだで 1 サンプルずつ目標へ近づける
        const float target = static_cast<float> (std::max (1.0, s.predelaySeconds * sampleRate));
        if (! predelayStarted)
        {
            predelaySamples = target;
            predelayStarted = true;
        }
        predelayStep = (target - predelaySamples) / static_cast<float> (std::max (1, numSamples));

        // 入口の拡散 (ステレオで長さを変える)
        static constexpr std::array<float, numDiffusers> diffMs{4.7f, 3.6f, 12.7f, 9.3f};
        const float scale = sizeScaleFor (s.size);
        for (size_t c = 0; c < 2; ++c)
            for (size_t i = 0; i < numDiffusers; ++i)
                inputDiffusers[c][i].setDelay (
                    static_cast<int> (diffMs[i] * (c == 0 ? 1.0f : 1.13f) * 0.001f * scale * static_cast<float> (sampleRate)));
        diffusionGain = 0.72f * s.diffusion;

        // 形ごとの残響の長さ: Natural は Decay そのもの。Reverse / Gated は Decay が「膨らむ長さ / 切れるまでの時間」
        // なので、その間に響きが痩せないよう、ループの中の響きはそれより長く残す
        Fdn::Settings f;
        f.sizeScale = scale;
        f.darkness = s.darkness;
        f.motion = s.motion;
        f.shimmer = s.shimmer;
        f.loopDiffusion = s.diffusion;
        f.freeze = s.freeze;
        switch (s.shape)
        {
            case 1: f.t60 = s.decaySeconds * 3.0f + 1.0f; break;
            case 2: f.t60 = s.decaySeconds * 2.0f + 0.5f; break;
            default: f.t60 = s.decaySeconds; break;
        }
        fdn.update (f);

        // Low Cut / High Cut (12 dB/oct)
        lowCut = skp::dsp::makeHighPass (s.lowCutHz, skp::dsp::butterworthQ, sampleRate);
        highCut = skp::dsp::makeLowPass (s.highCutHz, skp::dsp::butterworthQ, sampleRate);
    }

    void process (float inL, float inR, float& wetL, float& wetR) noexcept
    {
        // ---- Predelay と、そのくり返し (Feedback) ----
        predelaySamples += predelayStep;
        const float pdL = predelayLines[0].read (predelaySamples - 1.0f);
        const float pdR = predelayLines[1].read (predelaySamples - 1.0f);
        // 戻りのリミッター: くり返しが 0 dBFS を超えそうなときだけ、戻す量を下げる (Feedback 100 % でも鳴り続けて発散しない)
        const float peak = std::max (std::abs (pdL), std::abs (pdR)) * settings.feedback;
        const float target = peak > limiterCeiling ? limiterCeiling / peak : 1.0f;
        limiterGain = target < limiterGain ? target : limiterGain + (target - limiterGain) * limiterRelease;
        const float fb = settings.feedback * limiterGain;
        predelayLines[0].push (inL + fb * pdL);
        predelayLines[1].push (inR + fb * pdR);

        // ---- Deep: 1 オクターブ下を、残響の入口で足す (ループの中だと下がり続けるので入口) ----
        // 使っていないあいだも遅延線には入れ続ける (止めると、次に上げたときに昔の音が鳴る)
        const float xL0 = deepShifters[0].process (pdL), xR0 = deepShifters[1].process (pdR);
        float xL = pdL + xL0 * settings.deep, xR = pdR + xR0 * settings.deep;

        // ---- 形のための入力の大きさ (Reverse / Gated のきっかけ) ----
        const float level = std::max (std::abs (xL), std::abs (xR));
        envelope = level > envelope ? level : envelope * envelopeFall;

        // ---- 入口の拡散 ----
        for (size_t i = 0; i < numDiffusers; ++i)
        {
            xL = inputDiffusers[0][i].process (xL, diffusionGain);
            xR = inputDiffusers[1][i].process (xR, diffusionGain);
        }

        float l = 0.0f, r = 0.0f;
        fdn.process (xL, xR, l, r);

        const float g = shapeEnvelope();
        l *= g;
        r *= g;

        if (settings.lowCutOn)
        {
            l = lowCutState[0].process (lowCut, l);
            r = lowCutState[1].process (lowCut, r);
        }
        if (settings.highCutOn)
        {
            l = highCutState[0].process (highCut, l);
            r = highCutState[1].process (highCut, r);
        }
        wetL = l;
        wetR = r;
    }

private:
    /**
        形の音量の包絡。
        - Natural: いつも 1
        - Gated: 入力があるあいだ開き、最後の入力から Decay のあいだ開いたままで、そのあと素早く閉じる
        - Reverse: 入力の立ち上がりで始まり、Decay のあいだ 0 から 1 へ膨らみ、膨らみきったら素早く切る
        Freeze 中は包絡も止める (いまの状態のまま鳴らし続ける。切れたあとなら無音のまま)
    */
    float shapeEnvelope() noexcept
    {
        if (settings.shape == 0)
        {
            shapeGain = 1.0f;
            return 1.0f;
        }
        if (settings.freeze)
            return shapeGain;

        const double dt = 1.0 / sampleRate;
        const bool loud = envelope > triggerLevel;
        float target = 0.0f;
        if (settings.shape == 2)
        {
            if (loud)
                shapeTimer = 0.0;
            else
                shapeTimer += dt;
            target = shapeTimer < settings.decaySeconds ? 1.0f : 0.0f;
            shapeGain += (target - shapeGain) * (target > shapeGain ? gateAttack : gateRelease);
            return shapeGain;
        }

        // Reverse
        if (! shapeOpen && loud && inputHold <= 0.0f)
        {
            shapeOpen = true;
            shapeTimer = 0.0;
        }
        if (shapeOpen)
        {
            shapeTimer += dt;
            const double t = shapeTimer / std::max (0.05, static_cast<double> (settings.decaySeconds));
            if (t >= 1.0)
            {
                shapeOpen = false;
                // 切ったあと、少し間を置いてから次の立ち上がりを待つ (入力が続くときに、切れ目がつながらないように)
                inputHold = 0.03f;
            }
            else
                target = static_cast<float> (t * t); // 始めはゆっくり、終わりに向けて大きく
        }
        if (inputHold > 0.0f)
            inputHold -= static_cast<float> (dt);
        shapeGain = shapeOpen ? target : shapeGain * (1.0f - gateRelease);
        return shapeGain;
    }

    /** 時定数 seconds で目標へ近づく、1 サンプルあたりの割合 */
    static float slewFor (double seconds, double sr) noexcept
    {
        return static_cast<float> (1.0 - std::exp (-1.0 / (seconds * sr)));
    }

    static constexpr size_t numDiffusers = 4;
    static constexpr float limiterCeiling = 0.98f;
    static constexpr float triggerLevel = 0.0158f; // -36 dBFS
    // 時間はサンプルレートから求める (prepare で)
    float limiterRelease = 0.0005f; // 約 40 ms
    float envelopeFall = 0.9995f;   // 約 40 ms で下がる
    float gateAttack = 0.02f;       // 約 1 ms で開く
    float gateRelease = 0.006f;     // 約 3.5 ms で閉じる

    double sampleRate = 48000.0;
    bool prepared = false;
    EngineSettings settings;
    std::array<DelayLine, 2> predelayLines;
    std::array<OctaveShifter, 2> deepShifters;
    std::array<std::array<Allpass, numDiffusers>, 2> inputDiffusers;
    Fdn fdn;
    skp::dsp::BiquadCoefficients lowCut, highCut;
    std::array<skp::dsp::BiquadState, 2> lowCutState, highCutState;
    float predelaySamples = 1.0f;
    float predelayStep = 0.0f;
    bool predelayStarted = false;
    float diffusionGain = 0.5f;
    float limiterGain = 1.0f;
    float envelope = 0.0f;
    float shapeGain = 0.0f;
    double shapeTimer = 0.0;
    bool shapeOpen = false;
    float inputHold = 0.0f;
};

} // namespace sora::dsp
