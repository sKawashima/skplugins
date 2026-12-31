namespace skp::ui
{

/** 全プラグイン共通の見た目。エディターのコンストラクタで setLookAndFeel し、デストラクタで外す */
class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider&) override;

    static const juce::Colour background;
    static const juce::Colour foreground;
    static const juce::Colour accent;
};

} // namespace skp::ui
