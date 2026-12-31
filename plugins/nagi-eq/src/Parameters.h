#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <skp/dsp/biquad.h>

#include <array>

/**
    NAGI EQ のパラメータの定義。

    ID (band1_freq など) とバージョンは、配布したあとに変えない (docs/plugin-formats.md)。
    種類 (type) とスロープ (slope) は選択肢の番号で保存するので、選択肢の並びも変えない
*/
namespace nagi
{

inline constexpr int maxBands = 24;
inline constexpr int parameterVersion = 1;

inline constexpr float minFreq = 10.0f, maxFreq = 20000.0f;
inline constexpr float minGain = -30.0f, maxGain = 30.0f;
inline constexpr float minQ = 0.025f, maxQ = 40.0f;
inline constexpr float minOutputGain = -24.0f, maxOutputGain = 24.0f;
/** ダブルクリックで足すベルと、初期状態のベルの Q */
inline constexpr float defaultBellQ = 0.7f;

/** スロープの選択肢。番号 + 1 が重ねる段の数 */
inline const juce::StringArray slopeNames{"12 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct"};
inline constexpr int defaultSlopeIndex = 1;

/** 種類の選択肢。並びは skp::dsp::BandType と同じ (実際に使う周波数の順) */
inline const juce::StringArray typeNames{"High Pass", "Low Shelf", "Bell", "High Shelf", "Low Pass"};
/** 右クリックメニューに出す日本語名と略号 */
inline const juce::StringArray typeLabels{juce::String::fromUTF8 ("ハイパス"), juce::String::fromUTF8 ("ローシェルフ"),
                                          juce::String::fromUTF8 ("ベル"), juce::String::fromUTF8 ("ハイシェルフ"),
                                          juce::String::fromUTF8 ("ローパス")};
inline const juce::StringArray typeShortNames{"HP", "LS", "BELL", "HS", "LP"};

enum class BandParam
{
    used,
    on,
    type,
    freq,
    gain,
    q,
    slope,
};

inline juce::String bandParamId (int band, BandParam p)
{
    static constexpr const char* suffix[] = {"used", "on", "type", "freq", "gain", "q", "slope"};
    return "band" + juce::String (band + 1) + "_" + suffix[static_cast<int> (p)];
}

inline const juce::String outputGainId{"output_gain"};

/** 初期状態のバンド。HP 30 Hz と、ベル 100 / 500 / 2k / 8k Hz。残りの枠は使っていない */
struct BandDefaults
{
    bool used;
    skp::dsp::BandType type;
    float freq;
    float q;
};

inline BandDefaults bandDefaults (int band)
{
    using T = skp::dsp::BandType;
    switch (band)
    {
    case 0:
        return {true, T::highPass, 30.0f, static_cast<float> (skp::dsp::butterworthQ)};
    case 1:
        return {true, T::bell, 100.0f, defaultBellQ};
    case 2:
        return {true, T::bell, 500.0f, defaultBellQ};
    case 3:
        return {true, T::bell, 2000.0f, defaultBellQ};
    case 4:
        return {true, T::bell, 8000.0f, defaultBellQ};
    default:
        return {false, T::bell, 1000.0f, defaultBellQ};
    }
}

/** 対数の目盛りの範囲 (周波数・Q) */
inline juce::NormalisableRange<float> logRange (float lo, float hi)
{
    return {lo, hi, [] (float start, float end, float t) { return start * std::pow (end / start, t); },
            [] (float start, float end, float v) { return std::log (v / start) / std::log (end / start); },
            [] (float start, float end, float v) { return juce::jlimit (start, end, v); }};
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    const auto freqText = [] (float v, int)
    {
        return v >= 1000.0f ? String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz"
                            : String (v, v < 100.0f ? 1 : 0) + " Hz";
    };
    // 表示が "2.00 kHz" なので、文字で入れるときも k / kHz を読む (無いと JUCE の既定は数字だけを読み、2 Hz になる)
    const auto freqValue = [] (const String& text)
    {
        const auto t = text.trim().toLowerCase();
        const float v = t.getFloatValue() * (t.containsChar ('k') ? 1000.0f : 1.0f);
        // "nan" なども読めてしまうので、有限でない値は 1 kHz にする
        return std::isfinite (v) ? v : 1000.0f;
    };
    // JUCE の既定の文字の読み方は "nan" なども数として読むので、有限でない値は fallback にする
    const auto finiteValue = [] (float fallback)
    {
        return [fallback] (const String& text)
        {
            const float v = text.getFloatValue();
            return std::isfinite (v) ? v : fallback;
        };
    };

    for (int b = 0; b < maxBands; ++b)
    {
        const auto d = bandDefaults (b);
        const auto name = "Band " + String (b + 1) + " ";
        const auto id = [b] (BandParam p) { return ParameterID{bandParamId (b, p), parameterVersion}; };

        auto group =
            std::make_unique<AudioProcessorParameterGroup> ("band" + String (b + 1), "Band " + String (b + 1), " | ");
        group->addChild (std::make_unique<AudioParameterBool> (id (BandParam::used), name + "Used", d.used));
        group->addChild (std::make_unique<AudioParameterBool> (id (BandParam::on), name + "On", true));
        group->addChild (std::make_unique<AudioParameterChoice> (id (BandParam::type), name + "Type", typeNames,
                                                                 static_cast<int> (d.type)));
        group->addChild (std::make_unique<AudioParameterFloat> (
            id (BandParam::freq), name + "Freq", logRange (minFreq, maxFreq), d.freq,
            AudioParameterFloatAttributes().withStringFromValueFunction (freqText).withValueFromStringFunction (
                freqValue)));
        group->addChild (std::make_unique<AudioParameterFloat> (
            id (BandParam::gain), name + "Gain", NormalisableRange<float> (minGain, maxGain), 0.0f,
            AudioParameterFloatAttributes()
                .withLabel ("dB")
                .withStringFromValueFunction ([] (float v, int) { return String (v, 1); })
                .withValueFromStringFunction (finiteValue (0.0f))));
        group->addChild (std::make_unique<AudioParameterFloat> (
            id (BandParam::q), name + "Q", logRange (minQ, maxQ), d.q,
            AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return String (v, v < 1.0f ? 3 : 2); })
                .withValueFromStringFunction (finiteValue (defaultBellQ))));
        group->addChild (std::make_unique<AudioParameterChoice> (id (BandParam::slope), name + "Slope", slopeNames,
                                                                 defaultSlopeIndex));
        layout.add (std::move (group));
    }

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID{outputGainId, parameterVersion}, "Output Gain",
        NormalisableRange<float> (minOutputGain, maxOutputGain), 0.0f,
        AudioParameterFloatAttributes()
            .withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return String (v, 1); })
            .withValueFromStringFunction (finiteValue (0.0f))));
    return layout;
}

/** バンドのパラメータの値の読み取り口 (オーディオスレッドと UI の両方から読む) */
struct BandParamPointers
{
    std::atomic<float>* used = nullptr;
    std::atomic<float>* on = nullptr;
    std::atomic<float>* type = nullptr;
    std::atomic<float>* freq = nullptr;
    std::atomic<float>* gain = nullptr;
    std::atomic<float>* q = nullptr;
    std::atomic<float>* slope = nullptr;

    bool isUsed() const noexcept { return used->load() >= 0.5f; }
    bool isOn() const noexcept { return on->load() >= 0.5f; }

    skp::dsp::BandSettings settings() const noexcept
    {
        skp::dsp::BandSettings s;
        s.type = static_cast<skp::dsp::BandType> (juce::jlimit (0, 4, static_cast<int> (type->load() + 0.5f)));
        s.freq = freq->load();
        s.gainDb = gain->load();
        s.q = q->load();
        s.sections = juce::jlimit (1, skp::dsp::maxSections, static_cast<int> (slope->load() + 0.5f) + 1);
        return s;
    }
};

inline std::array<BandParamPointers, maxBands> getBandPointers (juce::AudioProcessorValueTreeState& apvts)
{
    std::array<BandParamPointers, maxBands> p;
    for (int b = 0; b < maxBands; ++b)
    {
        auto& x = p[static_cast<size_t> (b)];
        x.used = apvts.getRawParameterValue (bandParamId (b, BandParam::used));
        x.on = apvts.getRawParameterValue (bandParamId (b, BandParam::on));
        x.type = apvts.getRawParameterValue (bandParamId (b, BandParam::type));
        x.freq = apvts.getRawParameterValue (bandParamId (b, BandParam::freq));
        x.gain = apvts.getRawParameterValue (bandParamId (b, BandParam::gain));
        x.q = apvts.getRawParameterValue (bandParamId (b, BandParam::q));
        x.slope = apvts.getRawParameterValue (bandParamId (b, BandParam::slope));
    }
    return p;
}

} // namespace nagi
