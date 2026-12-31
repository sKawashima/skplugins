#include "GifLoader.h"

GifLoader::GifLoader() : juce::Thread ("Beat GIF loader")
{
    startThread();
}

GifLoader::~GifLoader()
{
    cancelPendingUpdate();
    signalThreadShouldExit();
    notify();
    stopThread (-1);
}

void GifLoader::load (const juce::String& path)
{
    {
        const juce::ScopedLock sl (lock);
        pendingPath = path;
        hasPending = true;
        ++requestId;
        finished.reset();
    }
    notify();
}

void GifLoader::run()
{
    while (!threadShouldExit())
    {
        juce::String path;
        int id = 0;
        {
            const juce::ScopedLock sl (lock);
            if (hasPending)
            {
                path = pendingPath;
                id = requestId;
                hasPending = false;
            }
        }

        if (id == 0)
        {
            wait (-1);
            continue;
        }

        Result result;
        try
        {
            result = loadFile (path, id);
        }
        catch (const std::bad_alloc&)
        {
            // 上限の内でも、メモリが足りなければ確保に失敗する。スレッドを止めずに次の読み込みに備える
            result = {};
            result.path = path;
            result.status = Status::tooLarge;
        }
        catch (const std::exception&)
        {
            result = {};
            result.path = path;
            result.status = Status::unreadable;
        }

        if (threadShouldExit())
            return;

        {
            const juce::ScopedLock sl (lock);
            if (id != requestId)
                continue; // 読み込み中に次が頼まれた
            finished = std::move (result);
        }
        triggerAsyncUpdate();
    }
}

bool GifLoader::isStale (int id)
{
    const juce::ScopedLock sl (lock);
    return id != requestId;
}

namespace
{
juce::Image toImage (int width, int height, const std::vector<std::uint8_t>& rgba)
{
    juce::Image image (juce::Image::ARGB, width, height, false, juce::SoftwareImageType());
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

GifLoader::Result GifLoader::loadFile (const juce::String& path, int id)
{
    Result result;
    result.path = path;

    const juce::File file (path);
    juce::MemoryBlock bytes;
    if (!juce::File::isAbsolutePath (path) || !file.existsAsFile())
    {
        result.status = Status::notFound;
        return result;
    }
    if (!file.loadFileAsData (bytes))
    {
        result.status = Status::unreadable;
        return result;
    }

    // エディターを閉じたとき (threadShouldExit) と、次の読み込みを頼まれたときは、展開を途中でやめる
    const auto shouldStop = [this, id] { return threadShouldExit() || isStale (id); };
    auto decoded = beatgif::decodeGif (static_cast<const std::uint8_t*> (bytes.getData()), bytes.getSize(),
                                       beatgif::defaultMaxDecodedBytes, shouldStop);
    bytes.reset();

    switch (decoded.error)
    {
    case beatgif::GifError::none:
        break;
    case beatgif::GifError::tooLarge:
        result.status = Status::tooLarge;
        return result;
    case beatgif::GifError::notGif:
    case beatgif::GifError::corrupt:
    case beatgif::GifError::cancelled: // 捨てられる結果なので、何でもよい
        result.status = Status::unreadable;
        return result;
    }

    auto& animation = decoded.animation;
    result.frames.reserve (animation.frames.size());
    for (auto& rgba : animation.frames)
    {
        if (shouldStop())
            return result;
        result.frames.push_back (toImage (animation.width, animation.height, rgba));
        // 展開済みの画素は Image に移したら要らない。全フレーム分を二重に持たないよう、順に捨てる
        std::vector<std::uint8_t>().swap (rgba);
    }
    result.delaysMs = std::move (animation.delaysMs);
    result.status = Status::loaded;
    return result;
}

void GifLoader::handleAsyncUpdate()
{
    std::optional<Result> result;
    {
        const juce::ScopedLock sl (lock);
        result.swap (finished);
    }
    if (result.has_value() && onLoaded != nullptr)
        onLoaded (std::move (*result));
}
