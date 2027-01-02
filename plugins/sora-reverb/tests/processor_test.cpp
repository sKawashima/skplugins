// SORA Reverb のテスト。プロセッサーに試験信号を通し、壊れないこと (発散しない・NaN を出さない) と、
// Issue #48 で決めた振る舞い (天気・X・Mix・Freeze・Feedback・状態の保存) を確かめる。
// サンプルレートは 48 kHz、ブロックは 512 サンプル
#include "Parameters.h"
#include "PluginProcessor.h"
#include "Weathers.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace
{
using namespace sora;

constexpr double sr = 48000.0;
constexpr int blockSize = 512;

void setParam (SoraReverbProcessor& p, const char* id, float value)
{
    auto* param = p.parameters.getParameter (id);
    param->setValueNotifyingHost (p.parameters.getParameterRange (id).convertTo0to1 (value));
}

/** 細かいつまみは、並びの番号 (param::Knob) でも指せるようにする */
void setParam (SoraReverbProcessor& p, param::Knob k, float value) { setParam (p, param::knobs[static_cast<size_t> (k)].id, value); }

float getParam (SoraReverbProcessor& p, const char* id) { return p.parameters.getRawParameterValue (id)->load(); }

struct Stats
{
    double peak = 0.0;
    double energy = 0.0;
    bool finite = true;
};

/** seconds 秒ぶん流す。最初のサンプルにだけ impulse を入れ、ほかは input を入れ続ける */
Stats run (SoraReverbProcessor& p, double seconds, float impulse = 0.0f, float input = 0.0f)
{
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    Stats st;
    const int total = static_cast<int> (seconds * sr);
    bool first = true;
    for (int done = 0; done < total; done += blockSize)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                buffer.setSample (ch, i, input);
        if (first)
        {
            buffer.setSample (0, 0, impulse);
            buffer.setSample (1, 0, impulse);
            first = false;
        }
        p.processBlock (buffer, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
            {
                const double v = buffer.getSample (ch, i);
                if (! std::isfinite (v))
                    st.finite = false;
                st.peak = std::max (st.peak, std::abs (v));
                st.energy += v * v;
            }
    }
    return st;
}

std::unique_ptr<SoraReverbProcessor> makePlugin()
{
    auto p = std::make_unique<SoraReverbProcessor>();
    p->setPlayConfigDetails (2, 2, sr, blockSize);
    p->prepareToPlay (sr, blockSize);
    return p;
}
} // namespace

TEST_CASE ("天気の表: 38 種で、名前が重ならず、値が範囲に収まる", "[weathers]")
{
    REQUIRE (weathers.size() == 38);
    std::set<std::string> names;
    for (const auto& w : weathers)
    {
        INFO (w.name);
        names.insert (w.name);
        CHECK (w.character >= 0);
        CHECK (w.character <= 2);
        CHECK (w.shape >= 0);
        CHECK (w.shape <= 2);
        CHECK (w.xStart >= 0.0f);
        CHECK (w.xStart <= 100.0f);
        for (int k = 0; k < param::numKnobs; ++k)
        {
            const auto& spec = param::knobs[static_cast<size_t> (k)];
            const float v = w.values[static_cast<size_t> (k)];
            INFO (spec.id);
            CHECK (v >= spec.min);
            CHECK (v <= spec.max);
            CHECK (std::isfinite (w.xDelta[static_cast<size_t> (k)]));
        }
    }
    CHECK (names.size() == weathers.size());
    CHECK (findWeather (initialWeatherName) >= 0);
}

TEST_CASE ("つまみの値と回った位置の変換が、行って戻って一致する", "[params]")
{
    for (int k = 0; k < param::numKnobs; ++k)
        for (float p : {0.0f, 0.1f, 0.37f, 0.5f, 0.9f, 1.0f})
        {
            const float v = param::fromProportion (k, p);
            CHECK (param::toProportion (k, v) == Catch::Approx (p).margin (1.0e-4));
        }
}

TEST_CASE ("Sync の音符: 4 分音符の長さと、24 秒の上限", "[params]")
{
    CHECK (param::noteSeconds (param::noteDefault, 120.0) == Catch::Approx (0.25)); // 1/8 at 120 BPM
    // 4 小節 at 40 BPM = 24 秒、それより遅いテンポでも 24 秒で止める
    const int fourBars = static_cast<int> (param::notes.size()) - 1;
    CHECK (param::noteSeconds (fourBars, 40.0) == Catch::Approx (24.0));
    CHECK (param::noteSeconds (fourBars, 20.0) == Catch::Approx (param::maxSyncedPredelaySeconds));
}

TEST_CASE ("最初に挿したときの天気は Hoshizora で、いじった印は無い", "[state]")
{
    SoraReverbProcessor p;
    REQUIRE (p.getWeather() == findWeather ("Hoshizora"));
    CHECK_FALSE (p.isWeatherModified());
    const auto& w = weathers[static_cast<size_t> (p.getWeather())];
    CHECK (getParam (p, param::character) == Catch::Approx (w.character));
    CHECK (getParam (p, param::x) == Catch::Approx (w.xStart).margin (0.05));
    for (int k = 0; k < param::numKnobs; ++k)
        CHECK (getParam (p, param::knobs[static_cast<size_t> (k)].id)
               == Catch::Approx (w.values[static_cast<size_t> (k)]).epsilon (1.0e-3).margin (0.05));
}

TEST_CASE ("天気を選んでも Mix・Freeze・Sync は変わらず、つまみを動かすと「いじった」になる", "[state]")
{
    SoraReverbProcessor p;
    setParam (p, param::mix, 63.0f);
    setParam (p, param::predelaySync, 1.0f);
    const int yuudachi = findWeather ("Yuudachi");
    p.applyWeather (yuudachi);
    CHECK (p.getWeather() == yuudachi);
    CHECK_FALSE (p.isWeatherModified());
    CHECK (getParam (p, param::mix) == Catch::Approx (63.0f).margin (0.05));
    CHECK (getParam (p, param::predelaySync) > 0.5f);

    // Mix・Freeze・Sync は天気の値ではないので、動かしても「いじった」にならない
    setParam (p, param::mix, 20.0f);
    setParam (p, param::freeze, 1.0f);
    CHECK_FALSE (p.isWeatherModified());

    setParam (p, param::knobs[param::decay].id, 7.0f);
    CHECK (p.isWeatherModified());
    CHECK (p.getWeather() == yuudachi); // 色と X の上乗せは、その天気のまま

    // 選び直すと印が消える
    p.applyWeather (yuudachi);
    CHECK_FALSE (p.isWeatherModified());

    setParam (p, param::x, 70.0f);
    CHECK (p.isWeatherModified());
}

TEST_CASE ("X はつまみの値を書き換えず、天気の上乗せ量を足した値を、範囲の端で止めて効かせる", "[x]")
{
    SoraReverbProcessor p;
    const int i = findWeather ("Yuuyake");
    p.applyWeather (i);
    const auto& w = weathers[static_cast<size_t> (i)];
    setParam (p, param::x, 100.0f);
    for (int k = 0; k < param::numKnobs; ++k)
    {
        INFO (param::knobs[static_cast<size_t> (k)].id);
        const float base = getParam (p, param::knobs[static_cast<size_t> (k)].id);
        CHECK (base == Catch::Approx (w.values[static_cast<size_t> (k)]).epsilon (1.0e-3).margin (0.05)); // 書き換えない
        const float expected = param::clampKnob (k, base + w.xDelta[static_cast<size_t> (k)]);
        CHECK (p.getEffectiveKnob (k) == Catch::Approx (expected).epsilon (1.0e-4).margin (1.0e-3));
    }
}

TEST_CASE ("状態の保存: 天気の名前・いじった印・パラメータが戻り、戻したことを「いじった」と見なさない", "[state]")
{
    juce::MemoryBlock saved;
    {
        SoraReverbProcessor a;
        a.applyWeather (findWeather ("Tsurara"));
        setParam (a, param::knobs[param::size].id, 91.0f);
        setParam (a, param::mix, 44.0f);
        REQUIRE (a.isWeatherModified());
        a.getStateInformation (saved);
    }
    {
        SoraReverbProcessor b;
        b.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
        CHECK (b.getWeather() == findWeather ("Tsurara"));
        CHECK (b.isWeatherModified());
        CHECK (getParam (b, param::knobs[param::size].id) == Catch::Approx (91.0f).margin (0.05));
        CHECK (getParam (b, param::mix) == Catch::Approx (44.0f).margin (0.05));
    }
    {
        // いじっていない天気の状態を戻すと、印は無いまま
        SoraReverbProcessor a;
        a.applyWeather (findWeather ("Kasumi"));
        juce::MemoryBlock clean;
        a.getStateInformation (clean);
        SoraReverbProcessor b;
        b.setStateInformation (clean.getData(), static_cast<int> (clean.getSize()));
        CHECK (b.getWeather() == findWeather ("Kasumi"));
        CHECK_FALSE (b.isWeatherModified());
    }
}

TEST_CASE ("ステレオとモノの入力を受け、出力はステレオだけ", "[buses]")
{
    SoraReverbProcessor p;
    auto layout = [] (juce::AudioChannelSet in, juce::AudioChannelSet out)
    {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (in);
        l.outputBuses.add (out);
        return l;
    };
    using S = juce::AudioChannelSet;
    CHECK (p.checkBusesLayoutSupported (layout (S::stereo(), S::stereo())));
    CHECK (p.checkBusesLayoutSupported (layout (S::mono(), S::stereo())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (S::mono(), S::mono())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (S::stereo(), S::mono())));
}

TEST_CASE ("Mix 0 % ではドライの音がそのまま出る", "[mix]")
{
    auto p = makePlugin();
    setParam (*p, param::mix, 0.0f);
    p->prepareToPlay (sr, blockSize);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    for (int i = 0; i < blockSize; ++i)
    {
        buffer.setSample (0, i, std::sin (0.01f * static_cast<float> (i)) * 0.5f);
        buffer.setSample (1, i, std::cos (0.013f * static_cast<float> (i)) * 0.5f);
    }
    juce::AudioBuffer<float> dry (buffer);
    p->processBlock (buffer, midi);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < blockSize; ++i)
            CHECK (buffer.getSample (ch, i) == Catch::Approx (dry.getSample (ch, i)).margin (1.0e-6));
}

TEST_CASE ("38 種すべての天気で、インパルスの残響が鳴り、NaN にならず、発散しない", "[weathers][stability]")
{
    for (size_t i = 0; i < weathers.size(); ++i)
    {
        INFO (weathers[i].name);
        auto p = makePlugin();
        p->applyWeather (static_cast<int> (i));
        setParam (*p, param::mix, 100.0f);
        for (float x : {-1.0f, 100.0f}) // 天気の X のまま と、X 100 %
        {
            if (x >= 0.0f)
                setParam (*p, param::x, x);
            p->prepareToPlay (sr, blockSize);
            const auto st = run (*p, 4.0, 1.0f);
            CHECK (st.finite);
            CHECK (st.peak < 4.0);
            CHECK (st.energy > 1.0e-6);
        }
    }
}

TEST_CASE ("Natural の残響は、Decay のあと十分に小さくなる", "[decay]")
{
    auto p = makePlugin();
    p->applyWeather (findWeather ("Ukigumo"));
    setParam (*p, param::mix, 100.0f);
    setParam (*p, param::x, 0.0f);
    setParam (*p, param::feedback, 0.0f);
    setParam (*p, param::knobs[param::decay].id, 1.0f);
    setParam (*p, param::shimmer, 0.0f);
    setParam (*p, param::deep, 0.0f);
    p->prepareToPlay (sr, blockSize);
    const auto early = run (*p, 0.5, 1.0f);
    run (*p, 2.5);
    const auto late = run (*p, 0.5);
    // Decay 1 秒 (-60 dB までの時間) なので、3 秒後には最初の 0.5 秒よりずっと小さい
    CHECK (late.energy < early.energy * 1.0e-5);
}

TEST_CASE ("Freeze は今の残響を鳴らし続け、入力を入れない", "[freeze]")
{
    auto p = makePlugin();
    p->applyWeather (findWeather ("Juhyou"));
    setParam (*p, param::mix, 100.0f);
    p->prepareToPlay (sr, blockSize);
    run (*p, 0.3, 1.0f);
    setParam (*p, param::freeze, 1.0f);
    run (*p, 0.5);
    const auto a = run (*p, 1.0);
    run (*p, 8.0);
    const auto b = run (*p, 1.0);
    CHECK (b.finite);
    REQUIRE (a.energy > 1.0e-6);
    // 10 秒近く経っても、ほぼ同じ大きさで鳴り続ける (Darkness のローパスを外すので、痩せない)
    CHECK (b.energy > a.energy * 0.5);
    CHECK (b.energy < a.energy * 2.0);

    // Freeze 中に入力を入れても、響きは増えない
    const auto c = run (*p, 1.0, 0.0f, 0.5f);
    CHECK (c.energy < a.energy * 2.0);
}

TEST_CASE ("Feedback 100 % はくり返し続け、戻りのリミッターで発散しない", "[feedback]")
{
    auto p = makePlugin();
    p->applyWeather (findWeather ("Amaoto"));
    setParam (*p, param::mix, 100.0f);
    setParam (*p, param::x, 0.0f);
    setParam (*p, param::feedback, 100.0f);
    setParam (*p, param::knobs[param::predelay].id, 250.0f);
    setParam (*p, param::knobs[param::decay].id, 0.5f);
    p->prepareToPlay (sr, blockSize);
    run (*p, 0.1, 1.0f);
    run (*p, 10.0);
    const auto late = run (*p, 2.0);
    CHECK (late.finite);
    CHECK (late.peak < 4.0);
    CHECK (late.energy > 1.0e-4); // 12 秒後もまだくり返している

    // 大きな音を入れ続けても、発散しない
    const auto loud = run (*p, 5.0, 0.0f, 0.9f);
    CHECK (loud.finite);
    CHECK (loud.peak < 8.0);
}

TEST_CASE ("Shimmer 100 % と Freeze を重ねても発散しない", "[shimmer][stability]")
{
    auto p = makePlugin();
    p->applyWeather (findWeather ("Amanogawa"));
    setParam (*p, param::mix, 100.0f);
    setParam (*p, param::shimmer, 100.0f);
    setParam (*p, param::deep, 100.0f);
    setParam (*p, param::knobs[param::decay].id, 20.0f);
    p->prepareToPlay (sr, blockSize);
    const auto a = run (*p, 3.0, 0.0f, 0.3f);
    setParam (*p, param::freeze, 1.0f);
    const auto b = run (*p, 10.0);
    CHECK (a.finite);
    CHECK (b.finite);
    CHECK (b.peak < 8.0);
}

TEST_CASE ("Gated は入力が止まってから Decay のあとで切れる", "[shape]")
{
    auto p = makePlugin();
    p->applyWeather (findWeather ("Niwakaame"));
    setParam (*p, param::mix, 100.0f);
    setParam (*p, param::x, 0.0f);
    setParam (*p, param::feedback, 0.0f);
    setParam (*p, param::shape, 2.0f);
    setParam (*p, param::knobs[param::decay].id, 0.4f);
    setParam (*p, param::knobs[param::predelay].id, 0.0f);
    p->prepareToPlay (sr, blockSize);
    const auto open = run (*p, 0.3, 1.0f);
    run (*p, 0.5);
    const auto closed = run (*p, 0.5);
    REQUIRE (open.energy > 1.0e-6);
    CHECK (closed.energy < open.energy * 1.0e-4);
}

TEST_CASE ("Reverse は Decay のあいだ膨らんでから切れる", "[shape]")
{
    auto p = makePlugin();
    p->applyWeather (findWeather ("Hikoukigumo"));
    setParam (*p, param::mix, 100.0f);
    setParam (*p, param::x, 0.0f);
    setParam (*p, param::feedback, 0.0f);
    setParam (*p, param::shape, 1.0f);
    setParam (*p, param::knobs[param::decay].id, 1.0f);
    setParam (*p, param::knobs[param::predelay].id, 0.0f);
    p->prepareToPlay (sr, blockSize);
    const auto first = run (*p, 0.3, 1.0f); // 0〜0.3 秒
    const auto last = run (*p, 0.6);        // 0.3〜0.9 秒
    run (*p, 0.2);                          // 1 秒で切れる
    const auto after = run (*p, 0.5);       // 1.1〜1.6 秒
    CHECK (last.energy > first.energy); // 後ろほど大きい
    CHECK (after.energy < last.energy * 1.0e-3);
}

TEST_CASE ("モノ入力 → ステレオで、両方のチャンネルに残響が出る", "[buses]")
{
    SoraReverbProcessor p;
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (juce::AudioChannelSet::mono());
    l.outputBuses.add (juce::AudioChannelSet::stereo());
    REQUIRE (p.setBusesLayout (l));
    p.prepareToPlay (sr, blockSize);
    setParam (p, param::mix, 100.0f);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    double e[2] = {0.0, 0.0};
    for (int b = 0; b < 100; ++b)
    {
        buffer.clear();
        if (b == 0)
            buffer.setSample (0, 0, 1.0f);
        p.processBlock (buffer, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                e[ch] += buffer.getSample (ch, i) * buffer.getSample (ch, i);
    }
    CHECK (e[0] > 1.0e-6);
    CHECK (e[1] > 1.0e-6);
}

TEST_CASE ("prepareToPlay をもう一度呼ばれても、選んでいる性格の部屋のまま鳴る", "[character]")
{
    // 同じ天気で Character だけを変えた 2 つを、prepareToPlay を 2 回呼んでから鳴らし、音が違うことを見る
    auto render = [] (int character)
    {
        auto p = makePlugin();
        p->applyWeather (findWeather ("Kogarashi"));
        setParam (*p, param::mix, 100.0f);
        setParam (*p, param::character, static_cast<float> (character));
        run (*p, 0.1);
        p->prepareToPlay (sr, blockSize);
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        std::vector<float> out;
        for (int b = 0; b < 40; ++b)
        {
            buffer.clear();
            if (b == 0)
                buffer.setSample (0, 0, 1.0f);
            p->processBlock (buffer, midi);
            for (int i = 0; i < blockSize; ++i)
                out.push_back (buffer.getSample (0, i));
        }
        return out;
    };
    const auto close = render (0), wide = render (1), drift = render (2);
    double dCloseWide = 0.0, dDriftWide = 0.0;
    for (size_t i = 0; i < close.size(); ++i)
    {
        dCloseWide += std::abs (close[i] - wide[i]);
        dDriftWide += std::abs (drift[i] - wide[i]);
    }
    CHECK (dCloseWide > 1.0e-2);
    CHECK (dDriftWide > 1.0e-2);
}

TEST_CASE ("表示の文字を打ち込むと、その値になる (kHz・Off・s)", "[params]")
{
    SoraReverbProcessor p;
    auto valueFor = [&p] (param::Knob k, const char* text)
    {
        auto* param = p.parameters.getParameter (param::knobs[static_cast<size_t> (k)].id);
        return p.parameters.getParameterRange (param->paramID).convertFrom0to1 (param->getValueForText (text));
    };
    CHECK (valueFor (param::highCut, "12.0 kHz") == Catch::Approx (12000.0f).epsilon (1.0e-3));
    CHECK (valueFor (param::highCut, "Off") == Catch::Approx (20000.0f).epsilon (1.0e-3));
    CHECK (valueFor (param::lowCut, "Off") == Catch::Approx (20.0f).epsilon (1.0e-3));
    CHECK (valueFor (param::lowCut, "250 Hz") == Catch::Approx (250.0f).epsilon (1.0e-3));
    CHECK (valueFor (param::predelay, "1.5 s") == Catch::Approx (1500.0f).epsilon (1.0e-3));
    CHECK (valueFor (param::predelay, "80 ms") == Catch::Approx (80.0f).epsilon (1.0e-3));
}

TEST_CASE ("モノ入力でバイパスしても、右にもドライが出る", "[buses]")
{
    SoraReverbProcessor p;
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add (juce::AudioChannelSet::mono());
    l.outputBuses.add (juce::AudioChannelSet::stereo());
    REQUIRE (p.setBusesLayout (l));
    p.prepareToPlay (sr, blockSize);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    buffer.clear();
    for (int i = 0; i < blockSize; ++i)
        buffer.setSample (0, i, 0.5f);
    p.processBlockBypassed (buffer, midi);
    CHECK (buffer.getSample (1, 100) == Catch::Approx (0.5f));
}

TEST_CASE ("Predelay 0 ms で Feedback 100 % でも、直流がたまらない", "[feedback]")
{
    // かたよった入力 (正の値だけ) を入れ続け、出力の平均 (直流) を、Feedback 0 % のときと比べる
    // (残響そのものも入力の直流を通すので、Feedback のくり返しで増えないことを見る)
    auto meanFor = [] (float feedback)
    {
    auto p = makePlugin();
    p->applyWeather (findWeather ("Amaoto"));
    setParam (*p, param::mix, 100.0f);
    setParam (*p, param::x, 0.0f);
    setParam (*p, param::feedback, feedback);
    setParam (*p, param::predelay, 0.0f);
    setParam (*p, param::lowCut, 20.0f);
    p->prepareToPlay (sr, blockSize);
    // かたよった入力 (正の値だけ) を入れ続け、出力の平均 (直流) を見る
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    double sum = 0.0;
    int count = 0;
    for (int b = 0; b < 400; ++b)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                buffer.setSample (ch, i, (i % 64) < 8 ? 0.5f : 0.0f);
        p->processBlock (buffer, midi);
        if (b >= 200)
            for (int i = 0; i < blockSize; ++i, ++count)
                sum += buffer.getSample (0, i);
    }
    return std::abs (sum / count);
    };
    const double noFeedback = meanFor (0.0f), fullFeedback = meanFor (100.0f);
    CHECK (fullFeedback < noFeedback * 1.5 + 0.01);
}

TEST_CASE ("Sync で音符を大きく変えても、残響の入口が大きく跳ねない", "[predelay]")
{
    // 1/8 → 4 bars に変えたあとの 0.25 秒の大きさが、変える前と比べて極端に大きくならない
    // (なめらかに動かすと 32 倍速に近い逆再生が鳴り、大きな音になる)
    auto p = makePlugin();
    p->applyWeather (findWeather ("Kasumi"));
    setParam (*p, param::mix, 100.0f);
    setParam (*p, param::predelaySync, 1.0f);
    setParam (*p, param::predelayNote, static_cast<float> (param::noteDefault));
    p->prepareToPlay (sr, blockSize);
    const auto before = run (*p, 2.0, 0.0f, 0.2f);
    setParam (*p, param::predelayNote, static_cast<float> (param::notes.size() - 1));
    const auto after = run (*p, 0.25, 0.0f, 0.2f);
    CHECK (after.finite);
    CHECK (after.peak < before.peak * 2.0 + 0.05);
}
