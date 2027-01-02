#pragma once

#include <array>
#include <cmath>
#include <string_view>

/**
    SORA Reverb のパラメータ (Issue #48 で決めた表)。
    ID はリリース後に変えられない (docs/plugin-formats.md)。画面の名前は変えてよい
*/
namespace sora::param
{

inline constexpr int version = 1;

inline constexpr const char* mix = "mix";
inline constexpr const char* x = "x";
inline constexpr const char* character = "character";
inline constexpr const char* shape = "shape";
inline constexpr const char* freeze = "freeze";
inline constexpr const char* predelaySync = "predelay_sync";
inline constexpr const char* predelayNote = "predelay_note";

inline constexpr float mixDefault = 30.0f;
inline constexpr float xDefault = 0.0f;

enum class Character
{
    close = 0,
    wide = 1,
    drift = 2,
};
inline constexpr std::array<const char*, 3> characterNames{"Close", "Wide", "Drift"};
inline constexpr int characterDefault = 1; // Wide

enum class Shape
{
    natural = 0,
    reverse = 1,
    gated = 2,
};
inline constexpr std::array<const char*, 3> shapeNames{"Natural", "Reverse", "Gated"};
inline constexpr int shapeDefault = 0; // Natural

/**
    天気が変え、X が上乗せする「細かいつまみ」。並びは天気の表 (Weathers.h) の値の並びと同じ。
    並びはパラメータの ID には関わらないが、天気の表と一緒に変えること
*/
enum Knob
{
    predelay = 0,
    feedback,
    size,
    decay,
    diffusion,
    damp,
    mod,
    shimmer,
    deep,
    lowCut,
    highCut,
    numKnobs
};

/** 値の曲線。つまみの回り方 (正規化した値との対応) を決める */
enum class Curve
{
    linear,      // そのまま
    skewed,      // 小さい値ほど細かく回せる (平方根)
    logarithmic, // 周波数 (対数)
};

struct KnobSpec
{
    const char* id;
    const char* name; // 画面と DAW に出す名前
    float min, max, defaultValue;
    Curve curve;
    const char* unit;
};

inline constexpr std::array<KnobSpec, numKnobs> knobs{{
    {"predelay", "Predelay", 0.0f, 2000.0f, 20.0f, Curve::skewed, "ms"},
    {"feedback", "Feedback", 0.0f, 100.0f, 0.0f, Curve::linear, "%"},
    {"size", "Size", 0.0f, 100.0f, 60.0f, Curve::linear, "%"},
    {"decay", "Decay", 0.1f, 20.0f, 2.5f, Curve::skewed, "s"},
    {"diffusion", "Diffusion", 0.0f, 100.0f, 70.0f, Curve::linear, "%"},
    // ID は damp / mod のまま、画面の名前は Darkness / Motion (Issue #48)
    {"damp", "Darkness", 0.0f, 100.0f, 35.0f, Curve::linear, "%"},
    {"mod", "Motion", 0.0f, 100.0f, 20.0f, Curve::linear, "%"},
    {"shimmer", "Shimmer", 0.0f, 100.0f, 0.0f, Curve::linear, "%"},
    {"deep", "Deep", 0.0f, 100.0f, 0.0f, Curve::linear, "%"},
    {"low_cut", "Low Cut", 20.0f, 1000.0f, 100.0f, Curve::logarithmic, "Hz"},
    {"high_cut", "High Cut", 1000.0f, 20000.0f, 12000.0f, Curve::logarithmic, "Hz"},
}};

/** Low Cut はこの値以下で、High Cut はこの値以上でフィルターを掛けない (つまみの端) */
inline constexpr float lowCutOffHz = 20.5f;
inline constexpr float highCutOffHz = 19900.0f;

inline float clampKnob (int k, float v) noexcept
{
    const auto& s = knobs[static_cast<size_t> (k)];
    return std::fmin (s.max, std::fmax (s.min, v));
}

/** 値 → 0〜1 (つまみの回った位置)。画面の輪と、JUCE の NormalisableRange の両方で同じ式を使う */
inline float toProportion (int k, float v) noexcept
{
    const auto& s = knobs[static_cast<size_t> (k)];
    v = clampKnob (k, v);
    switch (s.curve)
    {
        case Curve::skewed: return std::sqrt ((v - s.min) / (s.max - s.min));
        case Curve::logarithmic: return std::log (v / s.min) / std::log (s.max / s.min);
        case Curve::linear: break;
    }
    return (v - s.min) / (s.max - s.min);
}

inline float fromProportion (int k, float p) noexcept
{
    const auto& s = knobs[static_cast<size_t> (k)];
    p = std::fmin (1.0f, std::fmax (0.0f, p));
    switch (s.curve)
    {
        case Curve::skewed: return s.min + (s.max - s.min) * p * p;
        case Curve::logarithmic: return s.min * std::pow (s.max / s.min, p);
        case Curve::linear: break;
    }
    return s.min + (s.max - s.min) * p;
}

// ---- Predelay の Sync の音符 (1/64 〜 4 小節。通常・付点・3 連。短い順。4 小節を超える付点の 4 小節は入れない) ----

struct NoteValue
{
    const char* label;
    double quarters; // 4 分音符いくつぶんか
};

inline constexpr std::array<NoteValue, 26> notes{{
    {"1/64 T", 1.0 / 16.0 * 2.0 / 3.0},
    {"1/64", 1.0 / 16.0},
    {"1/64 D", 1.0 / 16.0 * 1.5},
    {"1/32 T", 1.0 / 8.0 * 2.0 / 3.0},
    {"1/32", 1.0 / 8.0},
    {"1/32 D", 1.0 / 8.0 * 1.5},
    {"1/16 T", 0.25 * 2.0 / 3.0},
    {"1/16", 0.25},
    {"1/16 D", 0.25 * 1.5},
    {"1/8 T", 0.5 * 2.0 / 3.0},
    {"1/8", 0.5},
    {"1/8 D", 0.5 * 1.5},
    {"1/4 T", 2.0 / 3.0},
    {"1/4", 1.0},
    {"1/4 D", 1.5},
    {"1/2 T", 2.0 * 2.0 / 3.0},
    {"1/2", 2.0},
    {"1/2 D", 3.0},
    {"1 bar T", 4.0 * 2.0 / 3.0},
    {"1 bar", 4.0},
    {"1 bar D", 6.0},
    {"2 bars T", 8.0 * 2.0 / 3.0},
    {"2 bars", 8.0},
    {"2 bars D", 12.0},
    {"4 bars T", 16.0 * 2.0 / 3.0},
    {"4 bars", 16.0},
}};
inline constexpr int noteDefault = 10; // 1/8

/** Sync のときの Predelay の上限 (秒)。4/4 なら 40 BPM まで 4 小節が入る (Issue #48) */
inline constexpr double maxSyncedPredelaySeconds = 24.0;
/** Sync しないときの上限 (秒) */
inline constexpr double maxFreePredelaySeconds = 2.0;

inline double noteSeconds (int index, double bpm) noexcept
{
    if (index < 0)
        index = 0;
    if (index >= static_cast<int> (notes.size()))
        index = static_cast<int> (notes.size()) - 1;
    if (! (bpm > 1.0))
        bpm = 120.0;
    const double s = notes[static_cast<size_t> (index)].quarters * 60.0 / bpm;
    return s < maxSyncedPredelaySeconds ? s : maxSyncedPredelaySeconds;
}

} // namespace sora::param
