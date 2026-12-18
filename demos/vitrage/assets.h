#pragma once

#include "arena_objects.h"
#include "core/resources.h"
#include "core/texture.h"
#include "graphics/animation.h"
#include "graphics/atlas.h"
#include "graphics/font.h"
#include "graphics/sprite.h"
#include "level.h"

#include <array>
#include <cstddef>

namespace NeuexpEngine
{
class Renderer2D;
}

namespace Vitrage
{
struct UiSkin
{
    std::array<NeuexpEngine::Sprite, 4> wideButton;
    std::array<NeuexpEngine::Sprite, 4> smallButton;
    std::array<NeuexpEngine::Sprite, 4> checkOff;
    std::array<NeuexpEngine::Sprite, 4> checkOn;
};

struct BlockVisual
{
    std::array<NeuexpEngine::Sprite, 3> frames;
    NeuexpEngine::Color glow;
};

// Ресурсы демо загружаются один раз. Текстуры и атласы разделяют общие данные,
// поэтому спрайты можно свободно копировать в объекты сцены и элементы HUD.
struct Assets
{
    bool load(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::ResourceFiles& files,
        NeuexpEngine::ResourceError& error);

    void setTextureFilter(NeuexpEngine::TextureFilter filter);

    NeuexpEngine::Texture backdrop;
    NeuexpEngine::Texture field;

    std::array<BlockVisual, 6> blocks;
    std::array<NeuexpEngine::Animation, UpgradeKindCount> upgrades;
    UiSkin skin;

    NeuexpEngine::BitmapFont smallFont;
    NeuexpEngine::BitmapFont bodyFont;
    NeuexpEngine::BitmapFont titleFont;
};

constexpr std::size_t blockVisualIndex(BlockKind kind)
{
    return static_cast<std::size_t>(kind);
}

constexpr std::size_t upgradeVisualIndex(UpgradeKind kind)
{
    return static_cast<std::size_t>(kind);
}
}
