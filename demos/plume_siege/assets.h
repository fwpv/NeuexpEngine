#pragma once

#include "core/resources.h"
#include "core/texture.h"
#include "graphics/animation.h"
#include "graphics/atlas.h"
#include "graphics/sprite.h"

#include <array>

namespace NeuexpEngine
{
class Renderer2D;
}

namespace PlumeSiege
{
// Все графические ресурсы демо: текстуры фона, атласы птиц, блоков, целей, эффектов и GUI.
struct Assets
{
    bool load(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::ResourceFiles& files,
        NeuexpEngine::ResourceError& error);

    NeuexpEngine::Texture sky;
    NeuexpEngine::Texture hills;
    NeuexpEngine::Texture ground;

    NeuexpEngine::TextureAtlas cloudAtlas;
    NeuexpEngine::TextureAtlas birdAtlas;
    NeuexpEngine::TextureAtlas targetAtlas;
    NeuexpEngine::TextureAtlas launcherAtlas;
    NeuexpEngine::TextureAtlas effectsAtlas;
    NeuexpEngine::TextureAtlas uiAtlas;

    std::array<NeuexpEngine::Sprite, 2> clouds;
    NeuexpEngine::Sprite launcherBack;
    NeuexpEngine::Sprite launcherFront;

    // 0: intact, 1: cracked для каждого материала (отдельные текстуры 64x64 для тайлинга без растяжения).
    std::array<NeuexpEngine::Texture, 2> woodTextures;
    std::array<NeuexpEngine::Texture, 2> iceTextures;
    std::array<NeuexpEngine::Texture, 2> stoneTextures;
    std::array<NeuexpEngine::Texture, 2> crateTextures;

    NeuexpEngine::AnimationSet swiftBird;
    NeuexpEngine::AnimationSet hammerBird;
    NeuexpEngine::AnimationSet targetBot;

    NeuexpEngine::Sprite smokeParticle;
    NeuexpEngine::Sprite shardParticle;
    NeuexpEngine::Sprite sparkParticle;
    NeuexpEngine::Sprite ringParticle;

    std::array<NeuexpEngine::Sprite, 4> buttonImages;
    std::array<NeuexpEngine::Sprite, 4> checkboxOffImages;
    std::array<NeuexpEngine::Sprite, 4> checkboxOnImages;
};
}
