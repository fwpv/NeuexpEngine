#pragma once

#include "gui/element.h"
#include "graphics/renderer.h"

namespace Vitrage
{
// Панель меню с собственным оформлением: бумажная карточка с плоской тенью,
// рамкой и угловыми метками.
// Наследует контейнер, поэтому дети раскладываются обычными средствами GUI.
class MenuPanel final : public NeuexpEngine::Gui::Container
{
private:
    bool paint(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::Rect& bounds, float scale,
        NeuexpEngine::Gui::State state, NeuexpEngine::ResourceError& error) const override;
};
}
