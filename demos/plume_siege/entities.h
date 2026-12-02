#pragma once

#include "assets.h"
#include "core/math2d.h"
#include "core/resources.h"
#include "graphics/animation.h"
#include "scene/object.h"
#include "scene/scene.h"

#include <array>
#include <string>
#include <vector>

namespace PlumeSiege
{
enum class BirdKind
{
    Swift,  // Шершень-рывок: ускорение вперёд по нажатию во время полёта.
    Hammer  // Бронежук-волчок: летит дальше и раскручивается по часовой стрелке для таранного пробития.
};

enum class BlockMaterial
{
    Wood,
    Ice,
    Stone,
    Crate // Взрывной ящик: при разрушении создаёт радиальную ударную волну.
};

enum class BirdState
{
    Queued,
    Aiming,
    Flying,
    Settled
};

// Слои столкновений для демонстрации фильтрации пар в физике и запросах.
constexpr NeuexpEngine::CollisionLayer GroundLayer = 1U << 0;
constexpr NeuexpEngine::CollisionLayer StructureLayer = 1U << 1;
constexpr NeuexpEngine::CollisionLayer BirdLayer = 1U << 2;
constexpr NeuexpEngine::CollisionLayer TargetLayer = 1U << 3;
constexpr NeuexpEngine::CollisionLayer SensorLayer = 1U << 4;

// Параметры распарсенного уровня из level.txt.
struct BlockSpec
{
    BlockMaterial material = BlockMaterial::Wood;
    NeuexpEngine::Vector2 position;
    NeuexpEngine::Size2 size;
    float angleDegrees = 0;
};

struct TargetSpec
{
    NeuexpEngine::Vector2 position;
    float radius = 22;
};

struct LevelSpec
{
    bool load(const NeuexpEngine::ResourceFiles& files, const std::string& path,
        NeuexpEngine::ResourceError& error);

    NeuexpEngine::Vector2 slingshotAnchor{220, 518};
    float groundY = 580;
    std::vector<BirdKind> birds;
    std::vector<BlockSpec> blocks;
    std::vector<TargetSpec> targets;
};

// Игровой объект: птица-снаряд.
class BirdObject final : public NeuexpEngine::GameObject
{
public:
    BirdObject(BirdKind kind, const NeuexpEngine::AnimationSet& animations);

    BirdKind kind() const { return birdKind; }
    BirdState state() const { return flightState; }
    void setFlightState(BirdState value);
    bool abilityAvailable() const;
    bool hasImpacted() const { return impacted; }
    void markImpacted() { impacted = true; }
    void triggerAbility();
    bool isSpinActive() const { return spinActive && spinTimer > 0; }
    float radius() const { return birdRadius; }
    float settleTimer() const { return stillSeconds; }
    void resetSettleTimer() { stillSeconds = 0; }
    void addSettleTime(float deltaTime) { stillSeconds += deltaTime; }

    void update(float deltaTime) override;

private:
    BirdKind birdKind = BirdKind::Swift;
    BirdState flightState = BirdState::Queued;
    NeuexpEngine::AnimationSet animationSet;
    float birdRadius = 18;
    float stillSeconds = 0;
    float spinTimer = 0;
    bool abilityUsed = false;
    bool impacted = false;
    bool spinActive = false;
};

// Разрушаемый блок конструкции.
class BlockObject final : public NeuexpEngine::GameObject
{
public:
    BlockObject(BlockMaterial material, NeuexpEngine::Size2 size,
        const std::array<NeuexpEngine::Texture, 2>& textures);

    BlockMaterial material() const;
    float hitPoints() const;
    float maxHitPoints() const;
    bool applyDamage(float amount);
    bool isDestroyed() const;
    int scoreValue() const;
    NeuexpEngine::Color debrisColor() const;

    void draw(NeuexpEngine::Renderer2D& renderer) const override;

private:
    BlockMaterial blockMaterial = BlockMaterial::Wood;
    std::array<NeuexpEngine::Texture, 2> materialTextures;
    NeuexpEngine::Size2 blockSize;
    float hp = 100;
    float maxHp = 100;
};

// Цель уровня (механический жук).
class TargetObject final : public NeuexpEngine::GameObject
{
public:
    TargetObject(float radius, const NeuexpEngine::AnimationSet& animations);

    bool applyDamage(float amount);
    bool isDestroyed() const { return hp <= 0; }
    float hitPoints() const { return hp; }
    float maxHitPoints() const { return maxHp; }

    void update(float deltaTime) override;

private:
    NeuexpEngine::AnimationSet animationSet;
    float targetRadius = 22;
    float hp = 60;
    float maxHp = 60;
    float hurtFlash = 0;
};

// Визуальная частица (не участвует в физике, живёт по времени).
struct Particle
{
    NeuexpEngine::Sprite sprite;
    NeuexpEngine::Vector2 position;
    NeuexpEngine::Vector2 velocity;
    float angle = 0;
    float angularVelocity = 0;
    float scaleStart = 1;
    float scaleEnd = 0.2F;
    float age = 0;
    float lifetime = 0.6F;
    NeuexpEngine::Color tint;
};

// Всплывающие очки в мировых координатах (рисуются встроенным отладочным шрифтом).
struct ScorePopup
{
    std::string text;
    NeuexpEngine::Vector2 position;
    float age = 0;
    float lifetime = 0.9F;
    NeuexpEngine::Color color;
};
}
