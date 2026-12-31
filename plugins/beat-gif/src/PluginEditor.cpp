#include "PluginEditor.h"

namespace
{
// 見た目は Issue #7 で決めた案 A (点線の枠・ダーク)
const juce::Colour backgroundColour{0xff141414};
const juce::Colour borderColour{0xff3d3d3d};
const juce::Colour textColour{0xffa3a3a3};
const juce::Colour subTextColour{0xff8c8c8c};
const juce::Colour dragBorderColour{0xff5aa9ff};
const juce::Colour dragFillColour{0xff16202c};
const juce::Colour dragTextColour{0xffcfe4ff};

constexpr int cornerSize = 16;
// 虹色の背景が 1 周するあいだに、GIF が何周するか
constexpr int rainbowLoopsPerCycle = 4;

// 画像を表すアイコン (24 × 24 の格子で描いた枠・山・太陽)
juce::Path makeImageIcon()
{
    juce::Path p;
    p.addRoundedRectangle (3.0f, 4.0f, 18.0f, 16.0f, 2.0f);
    p.startNewSubPath (8.0f, 14.0f);
    p.lineTo (11.0f, 11.0f);
    p.lineTo (16.0f, 16.0f);
    p.startNewSubPath (14.0f, 12.0f);
    p.lineTo (16.0f, 10.0f);
    p.lineTo (21.0f, 15.0f);
    p.addEllipse (8.5f - 1.3f, 8.5f - 1.3f, 2.6f, 2.6f);
    return p;
}

juce::Image toImage (int width, int height, const std::vector<std::uint8_t>& rgba)
{
    juce::Image image (juce::Image::ARGB, width, height, false);
    const juce::Image::BitmapData bitmap (image, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < height; ++y)
    {
        const auto* src = rgba.data() + static_cast<std::size_t> (y) * static_cast<std::size_t> (width) * 4;
        for (int x = 0; x < width; ++x, src += 4)
        {
            auto* pixel = reinterpret_cast<juce::PixelARGB*> (bitmap.getPixelPointer (x, y));
            pixel->setARGB (src[3], src[0], src[1], src[2]);
            pixel->premultiply();
        }
    }
    return image;
}
} // namespace

BeatGifEditor::BeatGifEditor (BeatGifProcessor& p) : AudioProcessorEditor (p), gifProcessor (p)
{
    // setResizeLimits は今の大きさを制限に収め直し、resized() で保存済みの大きさを上書きするので、先に読んでおく
    const auto savedSize = gifProcessor.getEditorSize();

    setResizable (true, false);
    setResizeLimits (BeatGifProcessor::minEditorSize, BeatGifProcessor::minEditorSize, BeatGifProcessor::maxEditorSize,
                     BeatGifProcessor::maxEditorSize);

    corner = std::make_unique<juce::ResizableCornerComponent> (this, getConstrainer());
    addChildComponent (*corner);

    loader.onLoaded = [this] (GifLoader::Result&& result) { handleLoaded (std::move (result)); };
    gifProcessor.addChangeListener (this);

    setSize (savedSize.getWidth(), savedSize.getHeight());
    loadPathFromProcessor();
}

BeatGifEditor::~BeatGifEditor()
{
    gifProcessor.removeChangeListener (this);
}

void BeatGifEditor::paint (juce::Graphics& g)
{
    g.fillAll (backgroundColour);

    if (frames.empty() || dragging)
    {
        paintEmptyState (g);
        return;
    }

    rainbow::paint (g, getLocalBounds().toFloat(), gifProcessor.getBackgroundMode(), backgroundPhase);

    // 縦横比を保って枠を埋め、はみ出しを切る (Issue #7)
    g.drawImage (frames[static_cast<std::size_t> (currentFrame)], getLocalBounds().toFloat(),
                 juce::RectanglePlacement::fillDestination);
}

void BeatGifEditor::paintEmptyState (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto inset = juce::jmin (16.0f, juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.08f);
    const auto frame = bounds.reduced (inset);

    juce::Path outline;
    outline.addRoundedRectangle (frame.reduced (1.0f), 12.0f);

    if (dragging)
    {
        g.setColour (dragFillColour);
        g.fillPath (outline);
        g.setColour (dragBorderColour);
        g.strokePath (outline, juce::PathStrokeType (2.0f));
    }
    else
    {
        juce::Path dashed;
        const float dashes[] = {6.0f, 5.0f};
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (borderColour);
        g.fillPath (dashed);
    }

    const auto mainColour = dragging ? dragTextColour : textColour;
    const auto title = dragging ? juce::String ("Release to load") : juce::String ("Drop GIF");
    const auto sub = dragging ? juce::String() : statusMessage;

    const juce::Font titleFont{juce::FontOptions (15.0f)};
    const juce::Font subFont{juce::FontOptions (12.0f)};
    constexpr float iconSize = 40.0f;
    constexpr float gap = 12.0f;

    const auto content = frame.reduced (8.0f);
    const bool showIcon = content.getHeight() >= 120.0f;
    const float subHeight = sub.isEmpty() ? 0.0f : subFont.getHeight() + 6.0f;
    const float total = (showIcon ? iconSize + gap : 0.0f) + titleFont.getHeight() + subHeight;
    float y = content.getCentreY() - total * 0.5f;

    if (showIcon)
    {
        auto icon = makeImageIcon();
        const auto scale = iconSize / 24.0f;
        icon.applyTransform (
            juce::AffineTransform::scale (scale).translated (content.getCentreX() - iconSize * 0.5f, y));
        g.setColour (mainColour);
        g.strokePath (icon,
                      juce::PathStrokeType (1.6f * scale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        y += iconSize + gap;
    }

    g.setColour (mainColour);
    g.setFont (titleFont);
    g.drawFittedText (
        title, juce::Rectangle<float> (content.getX(), y, content.getWidth(), titleFont.getHeight()).toNearestInt(),
        juce::Justification::centred, 1);
    y += titleFont.getHeight();

    if (sub.isNotEmpty())
    {
        g.setColour (subTextColour);
        g.setFont (subFont);
        g.drawFittedText (
            sub,
            juce::Rectangle<float> (content.getX(), y + 6.0f, content.getWidth(), subFont.getHeight()).toNearestInt(),
            juce::Justification::centred, 1);
    }
}

void BeatGifEditor::resized()
{
    gifProcessor.setEditorSize (getWidth(), getHeight());
    // setResizeLimits が、つまみを作る前に resized() を呼ぶ
    if (corner != nullptr)
        corner->setBounds (getWidth() - cornerSize, getHeight() - cornerSize, cornerSize, cornerSize);
}

void BeatGifEditor::onVBlank()
{
    const bool showCorner = isMouseOver (true) || corner->isMouseButtonDown();
    if (corner->isVisible() != showCorner)
        corner->setVisible (showCorner);

    if (frames.empty())
        return;

    const auto loopBeats = beatgif::chooseLoopBeats (schedule.totalSeconds(), gifProcessor.getBpm());
    const auto ppq = gifProcessor.getPpqPosition();
    const auto frame = schedule.frameAt (beatgif::loopPhase (ppq, loopBeats));
    // 虹色の背景は、GIF が 4 周するあいだに 1 周する (Issue #7)
    const auto phase = beatgif::loopPhase (ppq, loopBeats * rainbowLoopsPerCycle);
    // 虹色の背景は止まっていなければ毎回描き直す。Off のときはフレームが変わったときだけ
    const bool backgroundMoves =
        gifProcessor.getBackgroundMode() != rainbow::Mode::off && !juce::exactlyEqual (phase, backgroundPhase);
    if (frame != currentFrame || backgroundMoves)
    {
        currentFrame = frame;
        backgroundPhase = phase;
        repaint();
    }
}

void BeatGifEditor::mouseUp (const juce::MouseEvent& e)
{
    if (frames.empty() || !e.mouseWasClicked() || !e.mods.isLeftButtonDown())
        return;
    gifProcessor.setBackgroundMode (rainbow::next (gifProcessor.getBackgroundMode()));
    repaint();
}

juce::String BeatGifEditor::firstGif (const juce::StringArray& files)
{
    for (const auto& path : files)
        if (juce::File (path).hasFileExtension ("gif"))
            return path;
    return {};
}

bool BeatGifEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return firstGif (files).isNotEmpty();
}

void BeatGifEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    dragging = true;
    repaint();
}

void BeatGifEditor::fileDragExit (const juce::StringArray&)
{
    dragging = false;
    repaint();
}

void BeatGifEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragging = false;
    repaint();

    const auto path = firstGif (files);
    if (path.isEmpty())
        return;

    gifProcessor.setGifPath (path);
    loadPathFromProcessor();
}

void BeatGifEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    // 状態の復元 (setStateInformation) やパスの変更のあと
    const auto size = gifProcessor.getEditorSize();
    if (size.getWidth() != getWidth() || size.getHeight() != getHeight())
        setSize (size.getWidth(), size.getHeight());
    loadPathFromProcessor();
}

void BeatGifEditor::loadPathFromProcessor()
{
    const auto path = gifProcessor.getGifPath();
    if (path == loadedPath)
        return;

    loadedPath = path;
    if (path.isEmpty())
    {
        frames.clear();
        schedule = {};
        statusMessage.clear();
        repaint();
        return;
    }
    loader.load (path);
}

void BeatGifEditor::handleLoaded (GifLoader::Result&& result)
{
    if (result.path != loadedPath)
        return;

    frames.clear();
    schedule = {};
    currentFrame = 0;
    statusMessage.clear();

    const auto fileName = juce::File (result.path).getFileName();
    switch (result.status)
    {
    case GifLoader::Status::loaded:
    {
        auto& animation = result.animation;
        frames.reserve (animation.frames.size());
        for (auto& rgba : animation.frames)
        {
            frames.push_back (toImage (animation.width, animation.height, rgba));
            // 展開済みの画素は Image に移したら要らない。全フレーム分を二重に持たないよう、順に捨てる
            std::vector<std::uint8_t>().swap (rgba);
        }
        schedule = beatgif::FrameSchedule (animation.delaysMs);
        break;
    }
    case GifLoader::Status::notFound:
        statusMessage = fileName + " not found";
        break;
    case GifLoader::Status::tooLarge:
        statusMessage = fileName + " is too large";
        break;
    case GifLoader::Status::unreadable:
        statusMessage = fileName + " could not be read";
        break;
    }

    onVBlank();
    repaint();
}
