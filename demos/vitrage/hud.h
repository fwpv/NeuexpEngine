#pragma once

#include "arena.h"
#include "arena_objects.h"
#include "assets.h"
#include "graphics/font.h"
#include "graphics/renderer.h"
#include "graphics/ui_view.h"
#include "localization/localization.h"

#include <array>
#include <string>

namespace Vitrage
{
std::string twoDigits(int value);
std::string formatNumber(int value);

class Hud
{
public:
    Hud(const Assets& assets, const NeuexpEngine::Localization& localization,
        const NeuexpEngine::UiView& view);

    void setTextFilter(NeuexpEngine::TextureFilter value) { filter = value; }
    bool drawHud(NeuexpEngine::Renderer2D& renderer, const Arena& arena, int best, bool playing,
        float realTime, NeuexpEngine::ResourceError& error);

private:
    const Assets& assets;
    const NeuexpEngine::Localization& localization;
    const NeuexpEngine::UiView& hudView;
    NeuexpEngine::TextureFilter filter = NeuexpEngine::TextureFilter::Nearest;
};
}
