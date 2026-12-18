#pragma once

#include "assets.h"
#include "collision/query.h"
#include "field.h"
#include "level.h"
#include "scene/object.h"
#include "upgrade.h"

#include <array>

namespace Vitrage
{
struct Ball
{
    // Учитываем только столкновения при сближении с поверхностью.
    bool bounce(const NeuexpEngine::GameObject& object, NeuexpEngine::Manifold& contact);

    NeuexpEngine::Vector2 position;
    NeuexpEngine::Vector2 velocity;
    bool attached = true;
    bool lost = false;
};

struct Bullet
{
    NeuexpEngine::Vector2 position;
    bool dead = false;
};

class BlockObject final : public NeuexpEngine::GameObject
{
public:
    BlockObject(BlockKind kind, const BlockVisual& art);

    BlockKind kind() const
    {
        return blockKind;
    }

    bool isAnchor() const
    {
        return blockKind == BlockKind::Anchor;
    }

    bool destroyed() const { return !isAnchor() && hitPoints == 0; }
    void hit();

    void setFilter(NeuexpEngine::TextureFilter filter);

    void update(float deltaTime) override;

    void draw(NeuexpEngine::Renderer2D& renderer) const override;

    static constexpr char Group[] = "block";

private:
    BlockKind blockKind;
    std::array<NeuexpEngine::Sprite, 3> frames;
    NeuexpEngine::Color glow;
    int maximumHitPoints;
    int hitPoints;
    float flash = 0;
};

class PaddleObject final : public NeuexpEngine::GameObject
{
public:
    PaddleObject();

    void setPointerTarget(float worldX, bool active);
    void setKeyboardAxis(float axis);
    void move(float deltaTime, bool wide);
    float velocityX() const { return velocity; }

    float widthValue() const
    {
        return width;
    }

    void setLaser(bool active)
    {
        laser = active;
    }

    void pulse()
    {
        pulseStrength = 1;
    }

    void update(float deltaTime) override;

    void draw(NeuexpEngine::Renderer2D& renderer) const override;

private:
    void setWidth(float value);

    float velocity = 0;
    float pointerX = 0;
    float keyboardAxis = 0;
    bool pointerActive = false;
    float width = PaddleBaseWidth;
    float pulseStrength = 0;
    bool laser = false;
};

class UpgradeObject final : public NeuexpEngine::GameObject
{
public:
    UpgradeObject(UpgradeKind kind, const NeuexpEngine::Animation& art, NeuexpEngine::Vector2 velocity);

    UpgradeKind kind() const
    {
        return pickupKind;
    }

    void setFilter(NeuexpEngine::TextureFilter filter)
    {
        animation.filter = filter;
    }

    void update(float deltaTime) override;

    void draw(NeuexpEngine::Renderer2D& renderer) const override;

private:
    UpgradeKind pickupKind;
    NeuexpEngine::Animation animation;
    NeuexpEngine::Color tint;
    float age = 0;
};
}
