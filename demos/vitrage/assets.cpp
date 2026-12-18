#include "assets.h"
#include "arena_objects.h"
#include "graphics/renderer.h"

#include <array>
#include <cstddef>
#include <initializer_list>
#include <string>
#include <string_view>

namespace Vitrage
{
namespace
{
constexpr std::array<const char*, 4> SkinStates{"normal", "hover", "pressed", "disabled"};
constexpr std::array<const char*, 6> BlockNames{
    "crystal", "hard", "core", "explosive", "gift", "anchor"};
constexpr std::array<const char*, UpgradeKindCount> UpgradeNames{
    "upgrade_wide", "upgrade_laser", "upgrade_multiball",
    "upgrade_slow", "upgrade_shield", "upgrade_life"};
constexpr std::array<NeuexpEngine::Color, 6> BlockGlows{{
    NeuexpEngine::Color{0.18F, 0.60F, 0.56F, 1.0F},
    NeuexpEngine::Color{0.60F, 0.30F, 0.59F, 1.0F},
    NeuexpEngine::Color{0.88F, 0.60F, 0.19F, 1.0F},
    NeuexpEngine::Color{0.88F, 0.35F, 0.20F, 1.0F},
    NeuexpEngine::Color{0.34F, 0.69F, 0.43F, 1.0F},
    NeuexpEngine::Color{0.42F, 0.46F, 0.53F, 1.0F},
}};

bool loadRegion(const NeuexpEngine::TextureAtlas& atlas, std::string_view name,
    NeuexpEngine::TextureFilter filter, NeuexpEngine::Sprite& result, NeuexpEngine::ResourceError& error)
{
    if (!atlas.createSprite(name, result)) {
        error = {NeuexpEngine::ResourceErrorCode::InvalidImage,
            "Missing atlas region: " + std::string(name)};
        return false;
    }
    result.filter = filter;
    return true;
}

bool loadStateSet(const NeuexpEngine::TextureAtlas& atlas, std::string_view prefix,
    std::array<NeuexpEngine::Sprite, 4>& result, NeuexpEngine::ResourceError& error)
{
    for (std::size_t index = 0; index < SkinStates.size(); ++index) {
        if (!loadRegion(atlas, std::string(prefix) + "_" + SkinStates[index],
                NeuexpEngine::TextureFilter::Linear, result[index], error)) {
            return false;
        }
    }
    return true;
}
}

bool Assets::load(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::ResourceFiles& files,
    NeuexpEngine::ResourceError& error)
{
    if (!renderer.loadTexture(files, "vitrage/backdrop.png", backdrop, error)
        || !renderer.loadTexture(files, "vitrage/field.png", field, error)) {
        return false;
    }

    NeuexpEngine::Texture blockTexture;
    if (!renderer.loadTexture(files, "vitrage/blocks.png", blockTexture, error)) {
        return false;
    }
    NeuexpEngine::TextureAtlas blockAtlas;
    if (!blockAtlas.load(blockTexture, files, "vitrage/blocks.atlas", error)) {
        return false;
    }
    for (std::size_t kind = 0; kind < blocks.size(); ++kind) {
        blocks[kind].glow = BlockGlows[kind];
        for (std::size_t stage = 0; stage < blocks[kind].frames.size(); ++stage) {
            // Игровые спрайты остаются чёткими при масштабировании и повороте,
            // в том числе во время показа блоков в меню.
            if (!loadRegion(blockAtlas, std::string(BlockNames[kind]) + "_" + std::to_string(stage),
                    NeuexpEngine::TextureFilter::Nearest, blocks[kind].frames[stage], error)) {
                return false;
            }
        }
    }

    NeuexpEngine::Texture upgradeTexture;
    if (!renderer.loadTexture(files, "vitrage/upgrades.png", upgradeTexture, error)) {
        return false;
    }
    NeuexpEngine::TextureAtlas upgradeAtlas;
    if (!upgradeAtlas.load(upgradeTexture, files, "vitrage/upgrades.atlas", error)) {
        return false;
    }
    for (std::size_t index = 0; index < upgrades.size(); ++index) {
        const std::string base = UpgradeNames[index];
        const std::string frame0 = base + "_0";
        const std::string frame1 = base + "_1";
        const std::string frame2 = base + "_2";
        const std::string frame3 = base + "_3";
        const std::initializer_list<std::string_view> frames{frame0, frame1, frame2, frame3};
        if (!upgrades[index].load(upgradeAtlas, frames, 0.12, error)) {
            return false;
        }
        upgrades[index].setMode(NeuexpEngine::AnimationMode::Loop);
        upgrades[index].filter = NeuexpEngine::TextureFilter::Nearest;
    }

    NeuexpEngine::Texture uiTexture;
    if (!renderer.loadTexture(files, "vitrage/ui.png", uiTexture, error)) {
        return false;
    }
    NeuexpEngine::TextureAtlas uiAtlas;
    if (!uiAtlas.load(uiTexture, files, "vitrage/ui.atlas", error)) {
        return false;
    }
    if (!loadStateSet(uiAtlas, "btn_wide", skin.wideButton, error)
        || !loadStateSet(uiAtlas, "btn_small", skin.smallButton, error)
        || !loadStateSet(uiAtlas, "check_off", skin.checkOff, error)
        || !loadStateSet(uiAtlas, "check_on", skin.checkOn, error)) {
        return false;
    }

    // Эксперимент: основной текст рисуется шрифтом fnt14 вместо fnt18.
    return renderer.loadFont(files, "font/fnt14.fnt", smallFont, error)
        && renderer.loadFont(files, "font/fnt14.fnt", bodyFont, error)
        && renderer.loadFont(files, "font/fnt20.fnt", titleFont, error);
}

void Assets::setTextureFilter(NeuexpEngine::TextureFilter filter)
{
    for (BlockVisual& block : blocks) {
        for (NeuexpEngine::Sprite& frame : block.frames) {
            frame.filter = filter;
        }
    }
    for (NeuexpEngine::Animation& upgrade : upgrades) {
        upgrade.filter = filter;
    }
}
}
