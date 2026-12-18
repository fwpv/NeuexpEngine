#pragma once

#include "collision/query.h"
#include "core/math2d.h"
#include "field.h"
#include "graphics/animation.h"
#include "graphics/sprite.h"
#include "level.h"
#include "scene/object.h"

#include <array>

namespace Vitrage
{
struct BlockVisual;

constexpr float EffectWideSeconds = 14;
constexpr float EffectLaserSeconds = 12;
constexpr float EffectSlowSeconds = 10;
constexpr float EffectShieldSeconds = 15;
constexpr float MaximumEffectSeconds = 26;
constexpr float SlowScale = 0.72F;

enum class UpgradeKind
{
    Wide,
    Laser,
    Multiball,
    Slow,
    Shield,
    Life,
    Count
};

constexpr int UpgradeKindCount = static_cast<int>(UpgradeKind::Count);

constexpr const char* upgradeNameKey(UpgradeKind kind)
{
    switch (kind) {
    case UpgradeKind::Wide:
        return "powerup.wide";
    case UpgradeKind::Laser:
        return "powerup.laser";
    case UpgradeKind::Multiball:
        return "powerup.multiball";
    case UpgradeKind::Slow:
        return "powerup.slow";
    case UpgradeKind::Shield:
        return "powerup.shield";
    case UpgradeKind::Life:
        return "powerup.life";
    case UpgradeKind::Count:
        break;
    }
    return "powerup.wide";
}

constexpr NeuexpEngine::Color upgradeColor(UpgradeKind kind)
{
    switch (kind) {
    case UpgradeKind::Wide:
        return {0.120F, 0.490F, 0.480F, 1};
    case UpgradeKind::Laser:
        return {0.660F, 0.200F, 0.450F, 1};
    case UpgradeKind::Multiball:
        return {0.680F, 0.420F, 0.080F, 1};
    case UpgradeKind::Slow:
        return {0.220F, 0.330F, 0.620F, 1};
    case UpgradeKind::Shield:
        return {0.120F, 0.480F, 0.340F, 1};
    case UpgradeKind::Life:
        return {0.700F, 0.220F, 0.320F, 1};
    case UpgradeKind::Count:
        break;
    }
    return {1, 1, 1, 1};
}

constexpr float upgradeDuration(UpgradeKind kind)
{
    switch (kind) {
    case UpgradeKind::Wide:
        return EffectWideSeconds;
    case UpgradeKind::Laser:
        return EffectLaserSeconds;
    case UpgradeKind::Slow:
        return EffectSlowSeconds;
    case UpgradeKind::Shield:
        return EffectShieldSeconds;
    case UpgradeKind::Multiball:
    case UpgradeKind::Life:
    case UpgradeKind::Count:
        return 0;
    }
    return 0;
}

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
