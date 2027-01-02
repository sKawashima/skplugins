#include "PluginEditor.h"

#include "Parameters.h"
#include "Theme.h"

namespace
{
using namespace shime;

// 配置 (設計の座標 760 × 400)
constexpr float topY = 20.0f, topH = 32.0f;
constexpr float modeX = 372.0f, modeW = 58.0f, modeGap = 2.0f;
constexpr float vuX = 210.0f, vuY = 80.0f, vuW = 340.0f, vuH = 196.0f;
constexpr float knobTop = 96.0f, knobDiameter = 128.0f, knobW = 180.0f;
constexpr float linkX = 310.0f, linkY = 300.0f, linkW = 140.0f, linkH = 36.0f;
} // namespace

ShimeCompEditor::ShimeCompEditor (ShimeCompProcessor& p) : AudioProcessorEditor (p), owner (p)
{
    auto setUpKnob = [this] (Knob& k, const char* id, std::unique_ptr<SliderAttachment>& attachment)
    {
        addAndMakeVisible (k);
        attachment = std::make_unique<SliderAttachment> (owner.parameters, id, k);
        // SliderAttachment はダブルクリックで初期値に戻す操作を有効にするので、作ったあとで止める (NAGI EQ / KOWANE と同じ)
        k.setDoubleClickReturnValue (false, 0.0);
    };
    setUpKnob (reductionKnob, param::reduction, reductionAttachment);
    setUpKnob (outputKnob, param::output, outputAttachment);
    reductionKnob.valueText = [this] { return juce::String (juce::roundToInt (reductionKnob.getValue())); };

    // Output は、手で決めた値に Link の分を足した、実際にかかる大きさを示す
    outputKnob.extra = [this] { return static_cast<double> (linkMakeupDb()); };
    outputKnob.valueText = [this]
    {
        const double total = outputKnob.getValue() + linkMakeupDb();
        return (total > 0.05 ? "+" : "") + juce::String (total, 1) + " dB";
    };
    outputKnob.note = [this]
    {
        const float m = linkMakeupDb();
        return m >= 0.05f ? "Link +" + juce::String (m, 1) + " dB" : juce::String();
    };

    addAndMakeVisible (vu);

    for (int i = 0; i < static_cast<int> (modeButtons.size()); ++i)
    {
        auto& b = modeButtons[static_cast<size_t> (i)];
        addAndMakeVisible (b);
        b.onClick = [this, i] { setParameter (param::mode, static_cast<float> (i)); };
    }

    addAndMakeVisible (transformerButton);
    transformerAttachment = std::make_unique<ButtonAttachment> (owner.parameters, param::transformer, transformerButton);

    addAndMakeVisible (linkButton);
    linkButton.setClickingTogglesState (false);
    linkButton.onClick = [this] { toggleLink(); };

    // 縦横比を保って拡縮する。setResizeLimits は今の大きさを収め直し、resized() で保存済みの大きさを上書きするので、先に読んでおく
    const auto saved = owner.getEditorSize();
    constexpr double aspect = theme::designWidth / theme::designHeight;
    setResizable (true, true);
    setResizeLimits (ShimeCompProcessor::minEditorWidth, juce::roundToInt (ShimeCompProcessor::minEditorWidth / aspect),
                     ShimeCompProcessor::maxEditorWidth, juce::roundToInt (ShimeCompProcessor::maxEditorWidth / aspect));
    getConstrainer()->setFixedAspectRatio (aspect);
    const int width = juce::jlimit (ShimeCompProcessor::minEditorWidth, ShimeCompProcessor::maxEditorWidth, saved.x);
    setSize (width, juce::roundToInt (width / aspect));
    constructed = true;

    lastTimerSeconds = juce::Time::getMillisecondCounterHiRes() * 0.001;
    timerCallback();
    startTimerHz (60);
}

ShimeCompEditor::~ShimeCompEditor()
{
    stopTimer();
}

juce::Rectangle<int> ShimeCompEditor::scaled (float x, float y, float w, float h) const
{
    const float s = getWidth() / theme::designWidth;
    return juce::Rectangle<float> (x * s, y * s, w * s, h * s).toNearestInt();
}

int ShimeCompEditor::currentMode() const
{
    return juce::jlimit (0, 3, juce::roundToInt (owner.parameters.getRawParameterValue (param::mode)->load()));
}

float ShimeCompEditor::linkMakeupDb() const
{
    if (owner.parameters.getRawParameterValue (param::link)->load() < 0.5f)
        return 0.0f;
    return dsp::Compressor::linkMakeupDb (static_cast<dsp::Mode> (currentMode()),
                                          owner.parameters.getRawParameterValue (param::reduction)->load(),
                                          owner.parameters.getRawParameterValue (param::output)->load());
}

void ShimeCompEditor::setParameter (const char* id, float value)
{
    if (auto* p = owner.parameters.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

void ShimeCompEditor::toggleLink()
{
    const bool on = owner.parameters.getRawParameterValue (param::link)->load() > 0.5f;
    const float out = owner.parameters.getRawParameterValue (param::output)->load();
    const auto mode = static_cast<dsp::Mode> (currentMode());
    const float reduction = owner.parameters.getRawParameterValue (param::reduction)->load();

    // オフにするとき: 自動で足していた分を Output に書き込む。オンにするとき: その分を Output から引く。
    // どちらも、切り替えの前後で実際にかかる大きさ (Output + 自動の分) を変えない
    const float newOut = on ? out + dsp::Compressor::linkMakeupDb (mode, reduction, out)
                            : out - dsp::referenceReductionDb (mode, reduction);
    setParameter (param::output, juce::jlimit (param::outputMinDb, param::outputMaxDb, newOut));
    setParameter (param::link, on ? 0.0f : 1.0f);
}

void ShimeCompEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    vu.update (owner.gainReductionDb.load(), juce::jlimit (0.0, 0.1, now - lastTimerSeconds));
    lastTimerSeconds = now;

    const int mode = currentMode();
    if (mode != shownMode)
    {
        shownMode = mode;
        const auto accent = theme::modeAccent[static_cast<size_t> (mode)];
        for (int i = 0; i < static_cast<int> (modeButtons.size()); ++i)
        {
            modeButtons[static_cast<size_t> (i)].setToggleState (i == mode, juce::dontSendNotification);
            modeButtons[static_cast<size_t> (i)].setAccent (accent);
        }
        transformerButton.setAccent (accent);
        reductionKnob.setAccent (accent);
        outputKnob.setAccent (accent);
        repaint();
    }
    linkButton.setToggleState (owner.parameters.getRawParameterValue (param::link)->load() > 0.5f,
                               juce::dontSendNotification);

    const float makeup = linkMakeupDb();
    if (std::abs (makeup - shownMakeup) > 1.0e-3f)
    {
        shownMakeup = makeup;
        outputKnob.repaint();
    }
}

void ShimeCompEditor::paint (juce::Graphics& g)
{
    const float s = getWidth() / theme::designWidth;
    g.fillAll (theme::panel);

    // ロゴ (印 + SHIME COMP)
    {
        auto symbol = theme::symbolPath();
        const float sym = 28.0f * s / 256.0f;
        symbol.applyTransform (juce::AffineTransform::scale (sym).translated (24.0f * s, 22.0f * s));
        g.setColour (theme::ink);
        g.strokePath (symbol, juce::PathStrokeType (theme::symbolStroke * sym, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));
        auto word = theme::wordmarkPath();
        const float w = 12.0f * s / 100.0f;
        word.applyTransform (juce::AffineTransform::scale (w).translated (62.0f * s, 30.0f * s));
        g.strokePath (word, juce::PathStrokeType (juce::jmax (1.0f, 1.3f * s), juce::PathStrokeType::mitered,
                                                  juce::PathStrokeType::square));
    }

    // モードの切り替えの地
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.fillRoundedRectangle (scaled (modeX - 3.0f, topY - 3.0f, 4 * modeW + 3 * modeGap + 6.0f, topH + 6.0f).toFloat(), 8.0f * s);

    // Link の説明
    g.setColour (theme::dim);
    g.setFont (theme::font (12.0f * s, 0.02f));
    g.drawText ("Output follows Reduction", scaled (linkX - 60.0f, linkY + linkH + 8.0f, linkW + 120.0f, 16.0f),
                juce::Justification::centred);
}

void ShimeCompEditor::resized()
{
    // 作っている途中の大きさ (setResizeLimits が収め直した仮の大きさ) は保存しない
    if (constructed)
        owner.setEditorSize (getWidth(), getHeight());

    const float s = getWidth() / theme::designWidth;
    for (int i = 0; i < static_cast<int> (modeButtons.size()); ++i)
        modeButtons[static_cast<size_t> (i)].setBounds (scaled (modeX + i * (modeW + modeGap), topY, modeW, topH));
    transformerButton.setBounds (scaled (626.0f, topY, 110.0f, topH));

    vu.setBounds (scaled (vuX, vuY, vuW, vuH));
    reductionKnob.setKnobDiameter (knobDiameter * s);
    outputKnob.setKnobDiameter (knobDiameter * s);
    reductionKnob.setBounds (scaled (110.0f - knobW * 0.5f, knobTop, knobW, knobDiameter + 80.0f));
    outputKnob.setBounds (scaled (650.0f - knobW * 0.5f, knobTop, knobW, knobDiameter + 80.0f));
    linkButton.setBounds (scaled (linkX, linkY, linkW, linkH));
}
