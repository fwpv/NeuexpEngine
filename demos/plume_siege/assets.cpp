#include "assets.h"

#include "graphics/renderer.h"

#include <array>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace PlumeSiege
{
namespace
{
bool loadRegion(const NeuexpEngine::TextureAtlas& atlas, std::string_view name,
    NeuexpEngine::Sprite& result, NeuexpEngine::ResourceError& error)
{
    if (!atlas.createSprite(name, result)) {
        error = {NeuexpEngine::ResourceErrorCode::InvalidImage,
            "Missing atlas region: " + std::string(name)};
        return false;
    }
    result.filter = NeuexpEngine::TextureFilter::Linear;
    return true;
}

std::vector<NeuexpEngine::AnimationSet::Clip> makeBirdClips(const char* prefix)
{
    const std::string base(prefix);
    return {
        {"idle", {base + "_idle", base + "_idle", base + "_idle", base + "_blink"}, 0.45},
        {"fly", {base + "_fly", base + "_idle"}, 0.12},
        {"ability", {base + "_ability"}, 1.0},
    };
}

const std::vector<NeuexpEngine::AnimationSet::Clip> TargetClips{
    {"idle", {"bot_idle", "bot_idle", "bot_idle", "bot_blink"}, 0.55},
    {"hurt", {"bot_hurt"}, 1.0},
};
}

bool Assets::load(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::ResourceFiles& files,
    NeuexpEngine::ResourceError& error)
{
    const std::array<std::pair<const char*, NeuexpEngine::Texture*>, 11> textures{{
        {"plume_siege/sky.png", &sky},
        {"plume_siege/hills.png", &hills},
        {"plume_siege/ground.png", &ground},
        {"plume_siege/wood_intact.png", &woodTextures[0]},
        {"plume_siege/wood_cracked.png", &woodTextures[1]},
        {"plume_siege/ice_intact.png", &iceTextures[0]},
        {"plume_siege/ice_cracked.png", &iceTextures[1]},
        {"plume_siege/stone_intact.png", &stoneTextures[0]},
        {"plume_siege/stone_cracked.png", &stoneTextures[1]},
        {"plume_siege/crate_intact.png", &crateTextures[0]},
        {"plume_siege/crate_cracked.png", &crateTextures[1]},
    }};
    for (const auto& [path, target] : textures) {
        if (!renderer.loadTexture(files, path, *target, error)) {
            return false;
        }
    }

    using Sheet = std::tuple<const char*, const char*, NeuexpEngine::TextureAtlas*, bool>;
    const std::array<Sheet, 6> sheets{{
        {"plume_siege/clouds.png", "plume_siege/clouds.atlas", &cloudAtlas, false},
        {"plume_siege/birds.png", "plume_siege/birds.atlas", &birdAtlas, true},
        {"plume_siege/targets.png", "plume_siege/targets.atlas", &targetAtlas, false},
        {"plume_siege/launcher.png", "plume_siege/launcher.atlas", &launcherAtlas, false},
        {"plume_siege/effects.png", "plume_siege/effects.atlas", &effectsAtlas, false},
        {"plume_siege/ui_skin.png", "plume_siege/ui_skin.atlas", &uiAtlas, false},
    }};
    for (const auto& [imagePath, atlasPath, atlasPtr, keepPixels] : sheets) {
        NeuexpEngine::Texture texture;
        if (!renderer.loadTexture(files, imagePath, texture, error, keepPixels)
            || !atlasPtr->load(texture, files, atlasPath, error)) {
            return false;
        }
    }

    if (!loadRegion(cloudAtlas, "cloud.0", clouds[0], error)
        || !loadRegion(cloudAtlas, "cloud.1", clouds[1], error)
        || !loadRegion(launcherAtlas, "back", launcherBack, error)
        || !loadRegion(launcherAtlas, "front", launcherFront, error)
        || !loadRegion(effectsAtlas, "smoke", smokeParticle, error)
        || !loadRegion(effectsAtlas, "shard", shardParticle, error)
        || !loadRegion(effectsAtlas, "spark", sparkParticle, error)
        || !loadRegion(effectsAtlas, "ring", ringParticle, error)) {
        return false;
    }

    if (!swiftBird.load(birdAtlas, makeBirdClips("swift"), error)
        || !hammerBird.load(birdAtlas, makeBirdClips("hammer"), error)
        || !targetBot.load(targetAtlas, TargetClips, error)) {
        return false;
    }
    swiftBird.setFilter(NeuexpEngine::TextureFilter::Linear);
    hammerBird.setFilter(NeuexpEngine::TextureFilter::Linear);
    targetBot.setFilter(NeuexpEngine::TextureFilter::Linear);

    const std::array<const char*, 3> states{"normal", "hover", "pressed"};
    for (std::size_t index = 0; index < states.size(); ++index) {
        if (!loadRegion(uiAtlas, std::string("btn_") + states[index], buttonImages[index], error)
            || !loadRegion(uiAtlas, std::string("chk_off_") + states[index], checkboxOffImages[index], error)
            || !loadRegion(uiAtlas, std::string("chk_on_") + states[index], checkboxOnImages[index], error)) {
            return false;
        }
    }
    return true;
}
}
