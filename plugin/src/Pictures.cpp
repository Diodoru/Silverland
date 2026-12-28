#include "Pictures.h"

#include "SceneLayout.h"

#include <BinaryData.h>

#include <algorithm>
#include <cmath>

namespace {

float sharpnessOf(const juce::Image& picture) {
    return static_cast<float>(picture.getWidth()) / static_cast<float>(scene::width);
}

} // namespace

const juce::Image& Pictures::get(std::size_t index) {
    struct File {
        const char* data;
        int size;
    };
    const std::array<File, count> files{{
        {BinaryData::ampoff_jpg, BinaryData::ampoff_jpgSize},
        {BinaryData::ampon_jpg, BinaryData::ampon_jpgSize},
        {BinaryData::cab_jpg, BinaryData::cab_jpgSize},
        {BinaryData::rackoff_jpg, BinaryData::rackoff_jpgSize},
        {BinaryData::rackon_jpg, BinaryData::rackon_jpgSize},
        {BinaryData::microphone_png, BinaryData::microphone_pngSize},
        {BinaryData::fader_png, BinaryData::fader_pngSize},
        {BinaryData::pedalsoff_jpg, BinaryData::pedalsoff_jpgSize},
        {BinaryData::pedalson_jpg, BinaryData::pedalson_jpgSize},
    }};
    juce::Image& image = m_images[index];
    if (image.isNull())
        image = juce::ImageFileFormat::loadFrom(files[index].data,
                                                static_cast<std::size_t>(files[index].size));
    return image;
}

void Pictures::drawPart(juce::Graphics& graphics, const juce::Image& picture,
                        juce::Rectangle<float> area, float opacity) {
    const juce::Graphics::ScopedSaveState state(graphics);
    graphics.reduceClipRegion(area.toNearestInt());
    graphics.setOpacity(opacity);
    graphics.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    graphics.drawImageTransformed(picture, juce::AffineTransform::scale(1 / sharpnessOf(picture)));
}

juce::Image Pictures::glowFrom(const juce::Image& picture, juce::Rectangle<float> area) {
    const auto pixels = (area * sharpnessOf(picture)).toNearestInt();
    auto glow = picture.getClippedImage(pixels).createCopy().convertedToFormat(juce::Image::ARGB);
    juce::Image::BitmapData data(glow, juce::Image::BitmapData::readWrite);
    const auto halfWidth = static_cast<float>(data.width) / 2;
    const auto halfHeight = static_cast<float>(data.height) / 2;
    for (int y = 0; y < data.height; ++y)
        for (int x = 0; x < data.width; ++x) {
            const float distance = std::hypot((static_cast<float>(x) + 0.5f) / halfWidth - 1,
                                              (static_cast<float>(y) + 0.5f) / halfHeight - 1);
            const float share = std::clamp((1 - distance) / 0.45f, 0.0f, 1.0f);
            data.setPixelColour(
                x, y, data.getPixelColour(x, y).withAlpha(share * share * (3 - 2 * share)));
        }
    return glow;
}
