#include "PluginEditor.h"

#include "Parameters.h"
#include "Theme.h"

#include <skp/dsp/decibels.h>
#include <skp/dsp/saturation.h>

namespace
{
using namespace homura;

// 配置 (設計の座標。Issue #35 の画面の案と同じ)
constexpr float curveX = 24.0f, panelTop = 88.0f, curveSize = 212.0f;
constexpr float spectrumX = 256.0f, spectrumW = 620.0f;
constexpr float harmonicsTop = 348.0f, harmonicsH = 112.0f;
constexpr float bigKnobRadius = 44.0f, smallKnobRadius = 24.0f;

/** 表示のピークが下がる速さ (1 回 = 1/30 秒ごとに掛ける割合。約 20 dB/秒) */
constexpr float peakFall = 0.92f;
} // namespace

HomuraSaturatorEditor::HomuraSaturatorEditor (HomuraSaturatorProcessor& p)
    : AudioProcessorEditor (p), owner (p), spectrumView (p.tap)
{
    characterKnob.startLabel = "ANALOG";
    characterKnob.endLabel = "TUBE";
    characterKnob.valueText = [] (double v)
    {
        const int tube = juce::roundToInt (v);
        if (tube <= 0)
            return juce::String ("ANALOG");
        if (tube >= 100)
            return juce::String ("TUBE");
        return juce::String (100 - tube) + " / " + juce::String (tube);
    };

    for (auto* v : std::initializer_list<juce::Component*>{&curveView, &spectrumView, &harmonicsView})
        addAndMakeVisible (v);

    auto attachKnob = [this] (Knob& k, const char* id)
    {
        addAndMakeVisible (k);
        sliderAttachments.push_back (std::make_unique<SliderAttachment> (owner.parameters, id, k));
        // SliderAttachment はダブルクリック / Alt+クリックで初期値に戻す操作を有効にするので、作ったあとで止める
        k.setDoubleClickReturnValue (false, 0.0);
    };
    attachKnob (driveKnob, param::drive);
    attachKnob (characterKnob, param::character);
    attachKnob (outputKnob, param::outputGain);
    addAndMakeVisible (linkButton);
    linkAttachment = std::make_unique<ButtonAttachment> (owner.parameters, param::link, linkButton);

    // 縦横比を保って拡縮する (Issue #35)。setResizeLimits は今の大きさを収め直し、
    // resized() で保存済みの大きさを上書きするので、先に読んでおく
    const auto saved = owner.getEditorSize();
    constexpr double aspect = theme::designWidth / theme::designHeight;
    setResizable (true, true);
    setResizeLimits (HomuraSaturatorProcessor::minEditorWidth,
                     juce::roundToInt (HomuraSaturatorProcessor::minEditorWidth / aspect),
                     HomuraSaturatorProcessor::maxEditorWidth,
                     juce::roundToInt (HomuraSaturatorProcessor::maxEditorWidth / aspect));
    getConstrainer()->setFixedAspectRatio (aspect);
    const int width = juce::jlimit (HomuraSaturatorProcessor::minEditorWidth, HomuraSaturatorProcessor::maxEditorWidth,
                                    saved.x);
    setSize (width, juce::roundToInt (width / aspect));
    constructed = true;

    timerCallback();
    startTimerHz (30);
}

HomuraSaturatorEditor::~HomuraSaturatorEditor()
{
    stopTimer();
}

juce::Rectangle<int> HomuraSaturatorEditor::scaled (float x, float y, float w, float h) const
{
    const float s = getWidth() / theme::designWidth;
    return juce::Rectangle<float> (x * s, y * s, w * s, h * s).toNearestInt();
}

void HomuraSaturatorEditor::timerCallback()
{
    const auto& params = owner.parameters;
    const float driveDb = params.getRawParameterValue (param::drive)->load();
    const double character = params.getRawParameterValue (param::character)->load() * 0.01;
    const bool link = params.getRawParameterValue (param::link)->load() > 0.5f;
    const float outputDb = params.getRawParameterValue (param::outputGain)->load();

    displayPeak = juce::jmax (owner.takeInputPeak(), displayPeak * peakFall);
    readout.peak = displayPeak;
    readout.drive = skp::dsp::dbToGain (driveDb);
    readout.character = character;
    readout.postGain = (link ? skp::dsp::saturation::linkGain (readout.drive, character) : 1.0)
                       * skp::dsp::dbToGain (outputDb);

    spectrumView.update (owner.currentSampleRate.load());
    curveView.repaint();
    harmonicsView.repaint();
    // SAT の数値はエディター自身が描く
    repaint (scaled (curveX, panelTop + curveSize, curveSize, 44.0f));
}

void HomuraSaturatorEditor::paint (juce::Graphics& g)
{
    const float s = getWidth() / theme::designWidth;
    g.fillAll (theme::background);

    // ロゴ (印 + HOMURA + SATURATOR)。設計の座標で、幅 198 の横組み
    {
        const float lx = 23.0f, ly = 14.0f, unit = 0.44f; // ロゴの SVG (450 × 120) を 0.44 倍
        auto symbol = theme::symbolPath();
        const float sym = 0.46875f * unit * s;
        symbol.applyTransform (juce::AffineTransform::scale (sym).translated (lx * s, ly * s));
        g.setColour (theme::accent);
        g.strokePath (symbol, juce::PathStrokeType (theme::symbolStroke * sym, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));

        auto homura = theme::homuraPath();
        const float k = 0.4f * unit * s;
        homura.applyTransform (juce::AffineTransform::scale (k).translated ((lx + 150.0f * unit) * s, (ly + 30.0f * unit) * s));
        g.setColour (theme::ink);
        g.strokePath (homura, juce::PathStrokeType (theme::homuraStroke * k, juce::PathStrokeType::mitered,
                                                    juce::PathStrokeType::square));

        auto saturator = theme::saturatorPath();
        const float v = 0.36f * k;
        saturator.applyTransform (
            juce::AffineTransform::scale (v).translated ((lx + 150.0f * unit) * s, (ly + (30.0f + 132.0f * 0.4f) * unit) * s));
        g.strokePath (saturator, juce::PathStrokeType (theme::saturatorStroke * v, juce::PathStrokeType::mitered,
                                                       juce::PathStrokeType::square));
    }

    // SAT (波の頭がつぶれた量)
    {
        const double squash = skp::dsp::saturation::squashDb (readout.peak, readout.drive, readout.character);
        const auto area = scaled (curveX + 6.0f, panelTop + curveSize + 12.0f, curveSize - 12.0f, 28.0f).toFloat();
        g.setColour (theme::dim);
        g.setFont (theme::font (12.0f * s, 0.1f));
        g.drawText ("SAT", area, juce::Justification::centredLeft);
        g.setColour (theme::accent);
        g.setFont (theme::font (22.0f * s, 0.0f, true));
        g.drawText (juce::String (squash, 1) + " dB", area.withTrimmedLeft (34.0f * s), juce::Justification::centredLeft);
    }
}

void HomuraSaturatorEditor::resized()
{
    // 作っている途中の大きさ (setResizeLimits が収め直した仮の大きさ) は保存しない
    if (constructed)
        owner.setEditorSize (getWidth(), getHeight());

    const float s = getWidth() / theme::designWidth;
    curveView.setBounds (scaled (curveX, panelTop, curveSize, curveSize));
    spectrumView.setBounds (scaled (spectrumX, panelTop, spectrumW, curveSize));
    harmonicsView.setBounds (scaled (curveX, harmonicsTop, curveSize, harmonicsH));

    // ノブ: (cx, cy) が輪の中心。部品は輪の上端から始まり、下にラベルと値
    auto placeKnob = [&] (Knob& k, float cx, float cy, float r, float width)
    {
        k.setRingRadius (r * s);
        const float top = cy - r - r * 0.08f - 1.0f;
        k.setBounds (scaled (cx - width * 0.5f, top, width, r * 2.2f + 46.0f));
    };
    placeKnob (driveKnob, 400.0f, 386.0f, bigKnobRadius, 150.0f);
    placeKnob (characterKnob, 580.0f, 386.0f, bigKnobRadius, 190.0f);
    placeKnob (outputKnob, 750.0f, 372.0f, smallKnobRadius, 100.0f);
    linkButton.setBounds (scaled (810.0f, 360.0f, 60.0f, 26.0f));
}
