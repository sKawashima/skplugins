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
        result.path = path;

        const juce::File file (path);
        juce::MemoryBlock bytes;
        if (!juce::File::isAbsolutePath (path) || !file.existsAsFile())
        {
            result.status = Status::notFound;
        }
        else if (!file.loadFileAsData (bytes))
        {
            result.status = Status::unreadable;
        }
        else
        {
            auto decoded = beatgif::decodeGif (static_cast<const std::uint8_t*> (bytes.getData()), bytes.getSize());
            switch (decoded.error)
            {
            case beatgif::GifError::none:
                result.status = Status::loaded;
                result.animation = std::move (decoded.animation);
                break;
            case beatgif::GifError::tooLarge:
                result.status = Status::tooLarge;
                break;
            case beatgif::GifError::notGif:
            case beatgif::GifError::corrupt:
                result.status = Status::unreadable;
                break;
            }
        }

        {
            const juce::ScopedLock sl (lock);
            if (id != requestId)
                continue; // 読み込み中に次が頼まれた
            finished = std::move (result);
        }
        triggerAsyncUpdate();
    }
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
