#pragma once

#include "arena.h"
#include "graphics/font.h"
#include "graphics/renderer.h"
#include "graphics/ui_view.h"
#include "localization/localization.h"
#include "resources.h"

#include <array>
#include <string>
#include <string_view>

namespace Vitrage
{
class Overlay
{
public:
    Overlay(const Assets& assets, const NeuexpEngine::Localization& localization,
        const NeuexpEngine::UiView& view);

    void setTextFilter(NeuexpEngine::TextureFilter value) { filter = value; }
    bool drawMenuBackground(NeuexpEngine::Renderer2D& renderer, float realTime,
        NeuexpEngine::ResourceError& error);
    bool drawHud(NeuexpEngine::Renderer2D& renderer, const Arena& arena, int best, bool playing,
        float realTime, NeuexpEngine::ResourceError& error);
    void drawShade(NeuexpEngine::Renderer2D& renderer, float alpha) const;

private:
    // У каждой надписи свои неизменные шрифт, ширина и выравнивание.
    // Храним только последнюю раскладку, в том числе для очков и таймеров.
    struct Label
    {
        NeuexpEngine::TextLayout layout;
        std::string text;
        float scale = 0;
    };

    bool drawText(NeuexpEngine::Renderer2D& renderer, Label& label, const NeuexpEngine::BitmapFont& font,
        std::string_view text, NeuexpEngine::Vector2 position, float scale, NeuexpEngine::Color color,
        NeuexpEngine::TextAlignment alignment, float wrapWidth, int layer, NeuexpEngine::ResourceError& error);

    const Assets& assets;
    const NeuexpEngine::Localization& localization;
    const NeuexpEngine::UiView& hudView;
    NeuexpEngine::TextureFilter filter = NeuexpEngine::TextureFilter::Nearest;

    Label kicker;
    Label title;
    Label tagline;
    Label description;
    Label heading;
    Label levelCaption;
    Label levelNumber;
    Label levelName;
    Label scoreCaption;
    Label score;
    Label combo;
    Label lives;
    Label footer;
    Label effects;
    std::array<Label, UpgradeKindCount> effectNames;
    std::array<Label, UpgradeKindCount> effectTimers;
    Label progress;
    Label blocks;
    Label bestCaption;
    Label bestScore;
    Label controls;
    Label controlsMove;
    Label controlsLaunch;
    Label controlsPause;
    Label launchHint;
};
}
