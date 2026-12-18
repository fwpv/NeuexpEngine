#pragma once

#include "core/math2d.h"

#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace NeuexpEngine
{
class Renderer2D;
}

namespace Vitrage
{
class Effects
{
public:
    void reset(std::uint32_t seed);
    void update(float deltaTime);
    void draw(NeuexpEngine::Renderer2D& renderer) const;

    void spawnBlockBurst(NeuexpEngine::Vector2 position, NeuexpEngine::Color color);
    void spawnExplosionBurst(NeuexpEngine::Vector2 position);
    void spawnSparks(NeuexpEngine::Vector2 position, NeuexpEngine::Color color, int count);
    void addPopup(NeuexpEngine::Vector2 position, int points, NeuexpEngine::Color tint);

private:
    struct Particle
    {
        NeuexpEngine::Vector2 position;
        NeuexpEngine::Vector2 velocity;
        NeuexpEngine::Color color;
        float life = 0;
        float maximumLife = 0;
        float size = 0;
        float gravity = 0;
        float drag = 0;
        float rotation = 0;
        float angularVelocity = 0;
        bool rectangle = false;
    };

    struct Shockwave
    {
        NeuexpEngine::Vector2 center;
        float startRadius = 0;
        float radius = 0;
        float maximumRadius = 0;
        float life = 0;
        float maximumLife = 0;
        NeuexpEngine::Color color;
    };

    struct Popup
    {
        NeuexpEngine::Vector2 position;
        std::string text;
        NeuexpEngine::Color color;
        float life = 0;
        float maximumLife = 1;
    };

    float randomUnit();
    void addParticle(const Particle& particle);
    void addShockwave(NeuexpEngine::Vector2 center, float startRadius, float maximumRadius, float life,
        NeuexpEngine::Color color);

    std::mt19937 rng;
    std::uniform_real_distribution<float> unit{0.0F, 1.0F};
    std::vector<Particle> particles;
    std::vector<Shockwave> shockwaves;
    std::vector<Popup> popups;
};
}
