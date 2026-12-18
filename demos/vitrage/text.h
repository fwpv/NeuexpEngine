#pragma once

#include "graphics/renderer.h"

#include <string>
#include <string_view>

namespace Vitrage
{
// У каждой надписи свои неизменные шрифт, ширина и выравнивание.
// Храним только последнюю раскладку, в том числе для очков и таймеров.
class TextLabel
{
public:
    bool draw(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::BitmapFont& font,
        std::string_view value, NeuexpEngine::Vector2 position, float textScale, NeuexpEngine::Color color,
        NeuexpEngine::TextAlignment alignment, float wrapWidth, int layer, NeuexpEngine::TextureFilter filter,
        NeuexpEngine::ResourceError& error);

private:
    NeuexpEngine::TextLayout layout;
    std::string lastText;
    float lastScale = 0;
};

std::string twoDigits(int value);
std::string formatNumber(int value);
}
