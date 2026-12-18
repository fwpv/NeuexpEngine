#pragma once

#include "arena.h"
#include "arena_objects.h"
#include "assets.h"
#include "graphics/font.h"
#include "graphics/renderer.h"
#include "graphics/ui_view.h"
#include "localization/localization.h"
#include "text.h"

#include <array>
#include <string>
#include <string_view>

namespace Vitrage
{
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

    TextLabel heading;
    TextLabel levelCaption;
    TextLabel levelNumber;
    TextLabel levelName;
    TextLabel scoreCaption;
    TextLabel score;
    TextLabel combo;
    TextLabel lives;
    TextLabel footer;
    TextLabel effects;
    std::array<TextLabel, UpgradeKindCount> effectNames;
    std::array<TextLabel, UpgradeKindCount> effectTimers;
    TextLabel progress;
    TextLabel blocks;
    TextLabel bestCaption;
    TextLabel bestScore;
    TextLabel controls;
    TextLabel controlsMove;
    TextLabel controlsLaunch;
    TextLabel controlsPause;
    TextLabel launchHint;
};
}
