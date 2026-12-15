#include "widgets.h"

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
    const float left = bounds.position.x;
    const float top = bounds.position.y;
    const float width = bounds.size.width;
    const float height = bounds.size.height;
    const float right = left + bounds.size.width;
    const float bottom = top + bounds.size.height;
    const NeuexpEngine::Color border = look.border;
    const NeuexpEngine::Color accent = look.accent;

    // Плоская смещённая тень и бумажная карточка в духе ретро-печати.
    NeuexpEngine::Color shadow = border;
    shadow.alpha *= 0.30F;
    renderer.drawRectangle(NeuexpEngine::Rect{left + 6, top + 6, width, height}, shadow);
    renderer.drawRectangle(NeuexpEngine::Rect{left, top, width, height}, look.background);
    renderer.drawRectangle(NeuexpEngine::Rect{left + 2, top + 2, width - 4, 8}, look.pressed);

    // Толстая тёмная рамка.
    renderer.drawRectangle(NeuexpEngine::Rect{left, top, width, 2}, border);
    renderer.drawRectangle(NeuexpEngine::Rect{left, bottom - 2, width, 2}, border);
    renderer.drawRectangle(NeuexpEngine::Rect{left, top + 2, 2, height - 4}, border);
    renderer.drawRectangle(NeuexpEngine::Rect{right - 2, top + 2, 2, height - 4}, border);

    // Вторая тонкая рамка и цветные угловые метки.
    NeuexpEngine::Color inner = border;
    inner.alpha *= 0.30F;
    renderer.drawRectangle(NeuexpEngine::Rect{left + 7, top + 7, width - 14, 1}, inner);
    renderer.drawRectangle(NeuexpEngine::Rect{left + 7, bottom - 8, width - 14, 1}, inner);
    renderer.drawRectangle(NeuexpEngine::Rect{left + 7, top + 8, 1, height - 16}, inner);
    renderer.drawRectangle(NeuexpEngine::Rect{right - 8, top + 8, 1, height - 16}, inner);
    constexpr float Marker = 10;
    renderer.drawRectangle(NeuexpEngine::Rect{left + 7, top + 7, Marker, Marker}, accent);
    renderer.drawRectangle(NeuexpEngine::Rect{left + 7, bottom - 7 - Marker, Marker, Marker}, accent);
    renderer.drawRectangle(NeuexpEngine::Rect{right - 7 - Marker, top + 7, Marker, Marker}, accent);
    renderer.drawRectangle(NeuexpEngine::Rect{right - 7 - Marker, bottom - 7 - Marker, Marker, Marker}, accent);
    return true;
}
}
