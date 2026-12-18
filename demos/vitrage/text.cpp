#include "text.h"

#include <cstddef>
#include <string>

namespace Vitrage
{
bool TextLabel::draw(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::BitmapFont& font,
    std::string_view text, NeuexpEngine::Vector2 position, float scale, NeuexpEngine::Color color, NeuexpEngine::TextAlignment alignment,
    float wrapWidth, int layer, NeuexpEngine::TextureFilter filter, NeuexpEngine::ResourceError& error)
{
    if (lastScale != scale || lastText != text) {
        NeuexpEngine::TextLayoutOptions options;
        options.width = wrapWidth;
        options.scale = scale;
        options.alignment = alignment;
        if (!layout.build(font, text, error, options)) {
            return false;
        }
        lastText = text;
        lastScale = scale;
    }
    NeuexpEngine::DrawOptions draw;
    draw.color = color;
    draw.layer = layer;
    renderer.drawText(layout, position, draw, filter);
    return true;
}

std::string twoDigits(int value)
{
    return (value < 10 ? "0" : "") + std::to_string(value);
}

std::string formatNumber(int value)
{
    std::string digits = std::to_string(value);
    for (int position = static_cast<int>(digits.size()) - 3; position > 0; position -= 3) {
        digits.insert(static_cast<std::size_t>(position), 1, ' ');
    }
    return digits;
}
}
