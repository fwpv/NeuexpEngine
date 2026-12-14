#include "widgets.h"

#include <algorithm>

namespace Vitrage
{
namespace UI = NeuexpEngine::Gui;

bool MenuPanel::paint(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::Rect& bounds, float,
    UI::State, NeuexpEngine::ResourceError&) const
{
    if (bounds.size.width <= 0 || bounds.size.height <= 0) {
        return true;
    }
    const UI::Style& look = style();
    renderer.drawGradientRectangle(bounds, look.background, look.pressed);

    // Верхний блик и диагональная грань отделяют панель от фона.
    renderer.drawRectangle(NeuexpEngine::Rect{bounds.position.x, bounds.position.y, bounds.size.width, 1},
        look.border);
    const NeuexpEngine::Polygon sheen{
        NeuexpEngine::Vector2{bounds.position.x + bounds.size.width * 0.55F, bounds.position.y + 2},
        NeuexpEngine::Vector2{bounds.position.x + bounds.size.width - 2, bounds.position.y + 2},
        NeuexpEngine::Vector2{bounds.position.x + bounds.size.width - 2,
            bounds.position.y + bounds.size.height * 0.30F},
        NeuexpEngine::Vector2{bounds.position.x + bounds.size.width * 0.78F,
            bounds.position.y + bounds.size.height * 0.30F},
    };
    NeuexpEngine::DrawOptions sheenOptions;
    sheenOptions.color = NeuexpEngine::Color{1, 1, 1, 0.022F};
    renderer.drawPolygon(sheen, sheenOptions);

    const float left = bounds.position.x;
    const float top = bounds.position.y;
    const float right = left + bounds.size.width;
    const float bottom = top + bounds.size.height;
    const NeuexpEngine::Color border = look.border;
    const NeuexpEngine::Color accent = look.accent;
    renderer.drawRectangle(NeuexpEngine::Rect{left, bottom - 1, bounds.size.width, 1}, border);
    renderer.drawRectangle(NeuexpEngine::Rect{left, top + 1, 1, bounds.size.height - 2}, border);
    renderer.drawRectangle(NeuexpEngine::Rect{right - 1, top + 1, 1, bounds.size.height - 2}, border);

    // Вторая тонкая рамка и угловые скобки.
    NeuexpEngine::Color inner = border;
    inner.alpha *= 0.28F;
    renderer.drawRectangle(NeuexpEngine::Rect{left + 5, top + 5, bounds.size.width - 10, 1}, inner);
    renderer.drawRectangle(NeuexpEngine::Rect{left + 5, bottom - 6, bounds.size.width - 10, 1}, inner);
    renderer.drawRectangle(NeuexpEngine::Rect{left + 5, top + 6, 1, bounds.size.height - 12}, inner);
    renderer.drawRectangle(NeuexpEngine::Rect{right - 6, top + 6, 1, bounds.size.height - 12}, inner);

    const float bracket = std::min(22.0F, std::min(bounds.size.width, bounds.size.height) * 0.16F);
    auto bracketSegment = [&renderer, &accent](NeuexpEngine::Vector2 position, NeuexpEngine::Size2 size) {
        renderer.drawRectangle(NeuexpEngine::Rect{position, size}, accent);
    };
    bracketSegment(NeuexpEngine::Vector2{left + 8, top + 8}, NeuexpEngine::Size2{bracket, 2});
    bracketSegment(NeuexpEngine::Vector2{left + 8, top + 8}, NeuexpEngine::Size2{2, bracket});
    bracketSegment(NeuexpEngine::Vector2{right - 8 - bracket, top + 8}, NeuexpEngine::Size2{bracket, 2});
    bracketSegment(NeuexpEngine::Vector2{right - 10, top + 8}, NeuexpEngine::Size2{2, bracket});
    bracketSegment(NeuexpEngine::Vector2{left + 8, bottom - 10}, NeuexpEngine::Size2{bracket, 2});
    bracketSegment(NeuexpEngine::Vector2{left + 8, bottom - 8 - bracket}, NeuexpEngine::Size2{2, bracket});
    bracketSegment(NeuexpEngine::Vector2{right - 8 - bracket, bottom - 10}, NeuexpEngine::Size2{bracket, 2});
    bracketSegment(NeuexpEngine::Vector2{right - 10, bottom - 8 - bracket}, NeuexpEngine::Size2{2, bracket});
    return true;
}
}
