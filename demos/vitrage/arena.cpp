#include "arena.h"

#include "collision/query.h"
#include "graphics/renderer.h"
#include "scene/object.h"
#include "scene/scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace Vitrage
{
namespace
{
namespace NE = NeuexpEngine;

constexpr float KeyboardPaddleSpeed = 900;
constexpr float PointerPaddleFollow = 30;
constexpr float LaserInterval = 0.34F;
constexpr float BulletRadius = 3.5F;
constexpr float BulletSpeed = 900;
constexpr float ClearDelay = 0.85F;
constexpr float UpgradeDropChance = 0.12F;
constexpr float ExplosiveDropChance = 0.30F;
constexpr float MaximumParticles = 700;
constexpr int MaximumBalls = 6;

constexpr NE::CollisionLayer BlockLayer = 1U << 0;
constexpr NE::CollisionLayer PaddleLayer = 1U << 1;
constexpr NE::CollisionLayer UpgradeLayer = 1U << 2;

NE::Color lighten(NE::Color color, float amount)
{
    color.red += (1.0F - color.red) * amount;
    color.green += (1.0F - color.green) * amount;
    color.blue += (1.0F - color.blue) * amount;
    return color;
}

NE::Color upgradeColor(UpgradeKind kind)
{
    switch (kind) {
    case UpgradeKind::Wide:
        return {0.34F, 0.90F, 1.0F, 1};
    case UpgradeKind::Laser:
        return {1.0F, 0.40F, 0.88F, 1};
    case UpgradeKind::Multiball:
        return {1.0F, 0.82F, 0.38F, 1};
    case UpgradeKind::Slow:
        return {0.56F, 0.70F, 1.0F, 1};
    case UpgradeKind::Shield:
        return {0.40F, 1.0F, 0.78F, 1};
    case UpgradeKind::Life:
        return {1.0F, 0.50F, 0.62F, 1};
    case UpgradeKind::Count:
        break;
    }
    return {1, 1, 1, 1};
}

void drawCapsule(NE::Renderer2D& renderer, NE::Vector2 center, float width, float height, NE::Color color,
    int layer, float order, float glow = 0)
{
    NE::DrawOptions options;
    options.color = color;
    options.layer = layer;
    options.order = order;
    NE::Color halo = color;
    halo.alpha = glow;
    if (halo.alpha > 0) {
        NE::DrawOptions glowOptions;
        glowOptions.color = halo;
        glowOptions.layer = layer;
        glowOptions.order = order - 0.5F;
        const float radius = (height + 10) * 0.5F;
        const float half = (width + 14) * 0.5F;
        renderer.drawRectangle(NE::Rect{center.x - half + radius, center.y - radius, width + 14 - 2 * radius,
            height + 10}, glowOptions);
        renderer.drawCircle(NE::Circle{{center.x - half + radius, center.y}, radius}, glowOptions,
            NE::ShapeFill::Filled, 24);
        renderer.drawCircle(NE::Circle{{center.x + half - radius, center.y}, radius}, glowOptions,
            NE::ShapeFill::Filled, 24);
    }
    if (width <= height) {
        renderer.drawCircle(NE::Circle{center, std::min(width, height) * 0.5F}, options, NE::ShapeFill::Filled, 24);
        return;
    }
    const float radius = height * 0.5F;
    const float half = width * 0.5F;
    renderer.drawRectangle(NE::Rect{center.x - half + radius, center.y - radius, width - 2 * radius, height}, options);
    renderer.drawCircle(NE::Circle{{center.x - half + radius, center.y}, radius}, options, NE::ShapeFill::Filled, 24);
    renderer.drawCircle(NE::Circle{{center.x + half - radius, center.y}, radius}, options, NE::ShapeFill::Filled, 24);
}

class BlockObject final : public NE::GameObject
{
public:
    BlockObject(BlockKind kind, const BlockVisual& art)
        : blockKind(kind)
        , frames(art.frames)
        , glow(art.glow)
        , maximumHitPoints(blockHitPoints(kind))
        , hitPoints(blockHitPoints(kind))
    {
        setGroup("block");
        setDrawLayer(2);
        for (NE::Sprite& frame : frames) {
            frame.size = NE::Size2{BlockWidth, BlockHeight};
            frame.transform.origin = NE::Vector2{BlockWidth * 0.5F, BlockHeight * 0.5F};
        }
        NE::Collider collision(NE::Box{NE::Vector2{}, NE::Size2{BlockWidth, BlockHeight}, 0});
        collision.layer = BlockLayer;
        collision.mask = 0;
        collider() = collision;
    }

    BlockKind kind() const { return blockKind; }
    bool isAnchor() const { return blockKind == BlockKind::Anchor; }

    // false, если блок разрушен; опора не получает повреждений.
    bool damage(int amount)
    {
        if (isAnchor()) {
            return false;
        }
        hitPoints = std::max(0, hitPoints - amount);
        flash = 1;
        return hitPoints <= 0;
    }

    void update(float deltaTime) override
    {
        flash = std::max(0.0F, flash - deltaTime * 7.0F);
    }

    void draw(NE::Renderer2D& renderer) const override
    {
        const NE::Vector2 center = transform().position;
        const int stage = std::clamp(maximumHitPoints - hitPoints, 0, 2);
        NE::DrawOptions glowOptions;
        glowOptions.color = glow;
        glowOptions.color.alpha = 0.08F + 0.18F * flash;
        glowOptions.layer = 1;
        glowOptions.order = -1;
        renderer.drawRectangle(NE::Rect{center.x - BlockWidth * 0.5F - 3, center.y - BlockHeight * 0.5F - 3,
            BlockWidth + 6, BlockHeight + 6}, glowOptions);

        NE::DrawOptions options;
        options.transform = transform().toAffine();
        options.layer = 2;
        NE::Sprite sprite = frames[static_cast<std::size_t>(stage)];
        renderer.drawSprite(sprite, options);

        if (flash > 0) {
            NE::DrawOptions flashOptions;
            flashOptions.color = NE::Color{1, 1, 1, flash * 0.45F};
            flashOptions.layer = 2;
            flashOptions.order = 1;
            renderer.drawRectangle(NE::Rect{center.x - BlockWidth * 0.5F, center.y - BlockHeight * 0.5F,
                BlockWidth, BlockHeight}, flashOptions);
        }
    }

private:
    BlockKind blockKind;
    std::array<NE::Sprite, 3> frames;
    NE::Color glow;
    int maximumHitPoints;
    int hitPoints;
    float flash = 0;
};

class PaddleObject final : public NE::GameObject
{
public:
    PaddleObject()
    {
        setGroup("paddle");
        setDrawLayer(4);
        setPose(NE::Vector2{(InteriorLeft + InteriorRight) * 0.5F, PaddleY});
        NE::Collider collision(NE::Box{NE::Vector2{}, NE::Size2{width, PaddleHeight}, 0});
        collision.layer = PaddleLayer;
        collision.mask = UpgradeLayer;
        collision.trigger = true;
        collider() = collision;
    }

    void setWidth(float value)
    {
        if (value == width) {
            return;
        }
        width = value;
        collider().shape = NE::Box{NE::Vector2{}, NE::Size2{width, PaddleHeight}, 0};
    }

    float widthValue() const { return width; }
    void setLaser(bool active) { laser = active; }
    void pulse() { pulseStrength = 1; }

    void update(float deltaTime) override
    {
        pulseStrength = std::max(0.0F, pulseStrength - deltaTime * 6.0F);
    }

    void draw(NE::Renderer2D& renderer) const override
    {
        const NE::Vector2 center = transform().position;
        const NE::Color glow = NE::Color{0.32F, 0.86F, 1.0F, 1};
        drawCapsule(renderer, center, width + 18, PaddleHeight + 12,
            NE::Color{glow.red, glow.green, glow.blue, 0.10F + 0.12F * pulseStrength}, 3, 0, 0);
        drawCapsule(renderer, center, width, PaddleHeight, NE::Color{0.05F, 0.14F, 0.27F, 1}, 4, 0, 0);
        drawCapsule(renderer, center, width - 8, PaddleHeight - 5,
            NE::Color{0.18F + 0.16F * pulseStrength, 0.60F, 0.80F + 0.10F * pulseStrength, 0.96F}, 4, 1, 0);
        NE::DrawOptions highlight;
        highlight.color = NE::Color{0.84F, 0.98F, 1.0F, 0.55F + 0.25F * pulseStrength};
        highlight.layer = 4;
        highlight.order = 2;
        renderer.drawRectangle(NE::Rect{center.x - width * 0.5F + 11, center.y - PaddleHeight * 0.5F + 2.5F,
            width - 22, 2}, highlight);
        if (laser) {
            for (float direction : {-1.0F, 1.0F}) {
                const NE::Vector2 cannon{center.x + direction * (width * 0.5F - 11), center.y - PaddleHeight * 0.5F - 2};
                NE::DrawOptions glowOptions;
                glowOptions.color = NE::Color{1.0F, 0.40F, 0.88F, 0.28F};
                glowOptions.layer = 4;
                glowOptions.order = 3;
                renderer.drawCircle(NE::Circle{cannon, 7}, glowOptions, NE::ShapeFill::Filled, 20);
                NE::DrawOptions coreOptions;
                coreOptions.color = NE::Color{1.0F, 0.78F, 0.95F, 1};
                coreOptions.layer = 4;
                coreOptions.order = 4;
                renderer.drawCircle(NE::Circle{cannon, 2.6F}, coreOptions, NE::ShapeFill::Filled, 16);
            }
        }
    }

private:
    float width = PaddleBaseWidth;
    float pulseStrength = 0;
    bool laser = false;
};

class UpgradeObject final : public NE::GameObject
{
public:
    UpgradeObject(UpgradeKind kind, const NE::Animation& art)
        : pickupKind(kind)
        , animation(art)
        , tint(upgradeColor(kind))
    {
        setGroup("upgrade");
        setDrawLayer(5);
        animation.size = NE::Size2{34, 34};
        animation.transform.origin = NE::Vector2{17, 17};
        animation.transform.rotation = 0;
        animation.setMode(NE::AnimationMode::Loop);
        animation.filter = NE::TextureFilter::Linear;
        animation.play();
        NE::Collider collision(NE::Circle{NE::Vector2{}, 15});
        collision.layer = UpgradeLayer;
        collision.mask = PaddleLayer;
        collider() = collision;
        NE::PhysicsBody settings;
        settings.type = NE::BodyType::Dynamic;
        settings.linearDamping = 1.0F;
        settings.angularDamping = 1.0F;
        settings.gravityScale = 0.55F;
        settings.velocity = NE::Vector2{0, 40};
        enablePhysics(settings);
    }

    UpgradeKind kind() const { return pickupKind; }

    void update(float deltaTime) override
    {
        age += deltaTime;
        animation.update(deltaTime);
    }

    void draw(NE::Renderer2D& renderer) const override
    {
        NE::DrawOptions glowOptions;
        glowOptions.color = tint;
        glowOptions.color.alpha = 0.10F + 0.05F * std::sin(age * 5.0F);
        glowOptions.layer = 4;
        glowOptions.order = 2;
        renderer.drawCircle(NE::Circle{transform().position, 22}, glowOptions, NE::ShapeFill::Filled, 24);
        NE::DrawOptions options;
        options.transform = transform().toAffine();
        options.layer = 5;
        renderer.drawSprite(animation, options);
    }

private:
    UpgradeKind pickupKind;
    NE::Animation animation;
    NE::Color tint;
    float age = 0;
};

struct Ball
{
    NE::Vector2 position;
    NE::Vector2 velocity;
    bool attached = true;
    bool lost = false;
};

struct Bullet
{
    NE::Vector2 position;
    bool dead = false;
};

struct Particle
{
    NE::Vector2 position;
    NE::Vector2 velocity;
    NE::Color color;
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
    NE::Vector2 center;
    float startRadius = 0;
    float radius = 0;
    float maximumRadius = 0;
    float life = 0;
    float maximumLife = 0;
    NE::Color color;
};

struct Popup
{
    NE::Vector2 position;
    std::string text;
    NE::Color color;
    float life = 0;
    float maximumLife = 1;
};
}

struct Arena::Impl
{
    explicit Impl(const Assets& resources)
        : assets(resources)
    {
        scene.physics().gravity = NE::Vector2{0, 520};
    }

    void start(const LevelData& data, int startLives, int startScore, std::uint32_t seed);
    void update(float deltaTime);

    void updateTimers(float deltaTime);
    void updatePaddle(float deltaTime);
    bool bouncePaddle(Ball& ball);
    bool bounceBlocks(Ball& ball);
    void bounceWalls(Ball& ball);
    void updateBalls(float deltaTime);
    void updateBullets(float deltaTime);
    void processContacts();
    void removeMissedUpgrades();
    void collectUpgrade(UpgradeKind kind, NE::Vector2 position);
    void spawnUpgrade(UpgradeKind kind, NE::Vector2 position);
    UpgradeKind chooseUpgrade();
    void spawnBlockBurst(NE::Vector2 position, NE::Color color);
    void spawnExplosionBurst(NE::Vector2 position);
    void spawnSparks(NE::Vector2 position, NE::Color color, int count);
    void addShockwave(NE::Vector2 center, float startRadius, float maximumRadius, float life,
        NE::Color color);
    void addPopup(NE::Vector2 position, int points, NE::Color color);
    void addParticle(const Particle& particle);
    void updateEffects(float deltaTime);
    void damageBlock(NE::ObjectId id, int amount, bool direct);
    void resolveExplosions();
    void loseLife();
    void finalizeClear();
    void respawnBall();
    void launchAttached();
    void fireLaser();
    float currentBallSpeed() const;
    float randomUnit();
    NE::Vector2 attachedBallPosition() const;

    void draw(NE::Renderer2D& renderer) const;
    void drawFieldFrame(NE::Renderer2D& renderer) const;
    void drawBalls(NE::Renderer2D& renderer) const;
    void drawBullets(NE::Renderer2D& renderer) const;
    void drawShield(NE::Renderer2D& renderer) const;
    void drawEffects(NE::Renderer2D& renderer) const;

    const Assets& assets;
    NE::Scene scene;
    PaddleObject* paddle = nullptr;
    NE::ObjectId paddleId = 0;
    std::vector<NE::ObjectId> blockIds;
    std::vector<Ball> balls;
    std::vector<Bullet> bullets;
    std::vector<Particle> particles;
    std::vector<Shockwave> shockwaves;
    std::vector<Popup> popups;
    std::vector<SoundId> sounds;
    std::deque<NE::Vector2> pendingExplosions;

    LevelData level;
    LevelOutcome result = LevelOutcome::Playing;
    int levelStartScore = 0;
    int totalScore = 0;
    int clearBonus = 0;
    int lives = StartingLives;
    int totalBlocks = 0;
    int remainingBlocks = 0;
    int combo = 0;

    float elapsed = 0;
    float trauma = 0;
    float clearTimer = -1;
    float wideTimer = 0;
    float laserTimer = 0;
    float laserCooldown = 0;
    float slowTimer = 0;
    float shieldTimer = 0;
    float shieldSoundCooldown = 0;
    float paddleX = (InteriorLeft + InteriorRight) * 0.5F;
    float paddleWidth = PaddleBaseWidth;
    float paddleTargetWidth = PaddleBaseWidth;
    float paddleVelocity = 0;
    float pointerX = (InteriorLeft + InteriorRight) * 0.5F;
    float keyboardAxis = 0;
    bool pointerActive = false;
    bool launchRequested = false;
    bool slowActive = false;

    std::mt19937 rng{2026};
    std::uniform_real_distribution<float> unit{0.0F, 1.0F};
};

float Arena::Impl::randomUnit()
{
    return unit(rng);
}

NE::Vector2 Arena::Impl::attachedBallPosition() const
{
    return NE::Vector2{paddleX, PaddleY - PaddleHeight * 0.5F - BallRadius - 1.0F};
}

float Arena::Impl::currentBallSpeed() const
{
    const int destroyed = totalBlocks - remainingBlocks;
    const float speed = std::min(MaxBallSpeed, level.ballSpeed + static_cast<float>(destroyed) * 3.0F);
    return speed * (slowActive ? SlowScale : 1.0F);
}

void Arena::Impl::start(const LevelData& data, int startLives, int startScore, std::uint32_t seed)
{
    level = data;
    rng.seed(seed);
    result = LevelOutcome::Playing;
    levelStartScore = startScore;
    totalScore = startScore;
    clearBonus = 0;
    lives = std::clamp(startLives, 1, MaximumLives);
    totalBlocks = 0;
    remainingBlocks = 0;
    combo = 0;
    elapsed = 0;
    trauma = 0;
    clearTimer = -1;
    wideTimer = 0;
    laserTimer = 0;
    laserCooldown = 0;
    slowTimer = 0;
    shieldTimer = 0;
    shieldSoundCooldown = 0;
    slowActive = false;
    launchRequested = false;
    pointerActive = false;
    keyboardAxis = 0;
    paddleX = (InteriorLeft + InteriorRight) * 0.5F;
    pointerX = paddleX;
    paddleWidth = PaddleBaseWidth;
    paddleTargetWidth = paddleWidth;
    paddleVelocity = 0;

    scene.clear();
    scene.physics().gravity = NE::Vector2{0, 520};
    blockIds.clear();
    balls.clear();
    bullets.clear();
    particles.clear();
    shockwaves.clear();
    popups.clear();
    pendingExplosions.clear();
    sounds.clear();
    paddle = nullptr;
    paddleId = 0;

    for (std::size_t rowIndex = 0; rowIndex < level.rows.size(); ++rowIndex) {
        const std::string& row = level.rows[rowIndex];
        for (std::size_t column = 0; column < row.size(); ++column) {
            BlockKind kind = BlockKind::Crystal;
            if (!blockFromSymbol(row[column], kind)) {
                continue;
            }
            auto block = std::make_unique<BlockObject>(kind, assets.blocks[blockVisualIndex(kind)]);
            block->setPose(NE::Vector2{
                BlockGridLeft + static_cast<float>(column) * BlockCellWidth + BlockCellWidth * 0.5F,
                BlockGridTop + static_cast<float>(rowIndex) * BlockCellHeight + BlockCellHeight * 0.5F});
            const NE::ObjectId id = scene.add(std::move(block));
            blockIds.push_back(id);
            if (blockIsDestructible(kind)) {
                ++totalBlocks;
                ++remainingBlocks;
            }
        }
    }

    auto paddleObject = std::make_unique<PaddleObject>();
    paddleObject->setPose(NE::Vector2{paddleX, PaddleY});
    const NE::ObjectId createdPaddle = scene.add(std::move(paddleObject));
    paddleId = createdPaddle;
    paddle = dynamic_cast<PaddleObject*>(scene.find(paddleId));
    respawnBall();
}

void Arena::Impl::respawnBall()
{
    balls.clear();
    Ball ball;
    ball.position = attachedBallPosition();
    ball.attached = true;
    balls.push_back(ball);
    combo = 0;
}

void Arena::Impl::launchAttached()
{
    for (Ball& ball : balls) {
        if (ball.attached) {
            ball.attached = false;
            ball.velocity = NE::Vector2{0, -currentBallSpeed()};
        }
    }
}

void Arena::Impl::updateTimers(float deltaTime)
{
    wideTimer = std::max(0.0F, wideTimer - deltaTime);
    laserTimer = std::max(0.0F, laserTimer - deltaTime);
    slowTimer = std::max(0.0F, slowTimer - deltaTime);
    shieldTimer = std::max(0.0F, shieldTimer - deltaTime);
    shieldSoundCooldown = std::max(0.0F, shieldSoundCooldown - deltaTime);
    if (slowActive && slowTimer <= 0) {
        slowActive = false;
        const float inverse = 1.0F / SlowScale;
        for (Ball& ball : balls) {
            if (!ball.attached) {
                ball.velocity *= inverse;
            }
        }
    }
    if (laserTimer <= 0) {
        laserCooldown = 0;
    }
    paddleTargetWidth = PaddleBaseWidth * (wideTimer > 0 ? PaddleWideScale : 1.0F);
}

void Arena::Impl::updatePaddle(float deltaTime)
{
    const float previousX = paddleX;
    if (keyboardAxis != 0) {
        pointerActive = false;
        paddleX += keyboardAxis * KeyboardPaddleSpeed * deltaTime;
    } else if (pointerActive) {
        const float amount = 1.0F - std::exp(-PointerPaddleFollow * deltaTime);
        paddleX += (pointerX - paddleX) * amount;
    }
    const float half = paddleWidth * 0.5F;
    paddleX = std::clamp(paddleX, InteriorLeft + half, InteriorRight - half);
    paddleVelocity = deltaTime > 0 ? (paddleX - previousX) / deltaTime : 0;

    const float widthAmount = std::min(1.0F, deltaTime * 12.0F);
    paddleWidth += (paddleTargetWidth - paddleWidth) * widthAmount;
    // После сужения платформа не должна выйти за стену.
    const float newHalf = paddleWidth * 0.5F;
    paddleX = std::clamp(paddleX, InteriorLeft + newHalf, InteriorRight - newHalf);
    if (paddle != nullptr) {
        paddle->transform().position.x = paddleX;
        paddle->setWidth(paddleWidth);
        paddle->setLaser(laserTimer > 0);
    }
}

void Arena::Impl::bounceWalls(Ball& ball)
{
    if (ball.position.x - BallRadius < InteriorLeft) {
        ball.position.x = InteriorLeft + BallRadius;
        ball.velocity.x = std::abs(ball.velocity.x);
    } else if (ball.position.x + BallRadius > InteriorRight) {
        ball.position.x = InteriorRight - BallRadius;
        ball.velocity.x = -std::abs(ball.velocity.x);
    }
    if (ball.position.y - BallRadius < InteriorTop) {
        ball.position.y = InteriorTop + BallRadius;
        ball.velocity.y = std::abs(ball.velocity.y);
    }
    if (ball.position.y + BallRadius < InteriorBottom) {
        return;
    }
    if (shieldTimer > 0) {
        ball.position.y = InteriorBottom - BallRadius - 0.1F;
        ball.velocity.y = -std::abs(ball.velocity.y);
        if (shieldSoundCooldown <= 0) {
            sounds.push_back(SoundId::Shield);
            shieldSoundCooldown = 0.3F;
        }
        spawnSparks(NE::Vector2{ball.position.x, InteriorBottom - 2}, NE::Color{0.42F, 1.0F, 0.80F, 1}, 4);
        return;
    }
    ball.lost = true;
}

bool Arena::Impl::bouncePaddle(Ball& ball)
{
    const NE::Rect paddleRect{paddleX - paddleWidth * 0.5F, PaddleY - PaddleHeight * 0.5F,
        paddleWidth, PaddleHeight};
    NE::Manifold manifold;
    if (!NE::collide(NE::CollisionShape{NE::Circle{ball.position, BallRadius}},
            NE::CollisionShape{paddleRect}, manifold)) {
        return false;
    }
    if (NE::dot(ball.velocity, manifold.normal) <= 0) {
        return false;
    }
    ball.position -= manifold.normal * (manifold.depth + 0.2F);
    if (manifold.normal.y > 0.35F) {
        // Верхняя грань: угол зависит от точки удара и движения платформы.
        const float offset = std::clamp((ball.position.x - paddleX) / (paddleWidth * 0.5F), -1.0F, 1.0F);
        const float influence = std::clamp(paddleVelocity / 1600.0F, -0.22F, 0.22F);
        const float angle = std::clamp(offset * NE::degreesToRadians(62.0F) + influence,
            -1.15F, 1.15F);
        ball.velocity = NE::Vector2{std::sin(angle), -std::cos(angle)} * currentBallSpeed();
        ball.position.y = std::min(ball.position.y, PaddleY - PaddleHeight * 0.5F - BallRadius - 0.2F);
    } else {
        const float approach = NE::dot(ball.velocity, manifold.normal);
        ball.velocity -= 2.0F * approach * manifold.normal;
    }
    combo = 0;
    if (paddle != nullptr) {
        paddle->pulse();
    }
    sounds.push_back(SoundId::Paddle);
    trauma = std::min(1.0F, trauma + 0.025F);
    spawnSparks(NE::Vector2{ball.position.x, PaddleY - PaddleHeight * 0.5F}, NE::Color{0.58F, 0.94F, 1.0F, 1}, 4);
    return true;
}

bool Arena::Impl::bounceBlocks(Ball& ball)
{
    for (std::size_t index = 0; index < blockIds.size(); ++index) {
        const NE::ObjectId id = blockIds[index];
        BlockObject* block = dynamic_cast<BlockObject*>(scene.find(id));
        if (block == nullptr) {
            continue;
        }
        NE::Manifold manifold;
        if (!NE::collide(NE::CollisionShape{NE::Circle{ball.position, BallRadius}},
                block->collider().worldShape(block->transform()), manifold)
            || NE::dot(ball.velocity, manifold.normal) <= 0) {
            continue;
        }
        ball.position -= manifold.normal * (manifold.depth + 0.2F);
        const float approach = NE::dot(ball.velocity, manifold.normal);
        ball.velocity -= 2.0F * approach * manifold.normal;
        if (block->isAnchor()) {
            sounds.push_back(SoundId::BlockHit);
            spawnSparks(block->transform().position, assets.blocks[blockVisualIndex(BlockKind::Anchor)].glow, 4);
        } else {
            damageBlock(id, 1, true);
            resolveExplosions();
        }
        return true;
    }
    return false;
}

void Arena::Impl::updateBalls(float deltaTime)
{
    if (launchRequested) {
        launchAttached();
        launchRequested = false;
    }
    for (Ball& ball : balls) {
        if (ball.attached) {
            ball.position = attachedBallPosition();
            continue;
        }
        if (ball.lost) {
            continue;
        }
        const float speed = NE::length(ball.velocity);
        const float travel = speed * deltaTime;
        int steps = static_cast<int>(std::ceil(travel / (BallRadius * 0.7F)));
        steps = std::clamp(steps, 1, 6);
        const float stepTime = deltaTime / static_cast<float>(steps);
        for (int step = 0; step < steps; ++step) {
            ball.position += ball.velocity * stepTime;
            bounceWalls(ball);
            if (ball.lost) {
                break;
            }
            if (bouncePaddle(ball)) {
                break;
            }
            if (bounceBlocks(ball)) {
                break;
            }
            if (clearTimer >= 0) {
                break;
            }
        }
    }

    const auto removed = std::remove_if(balls.begin(), balls.end(),
        [](const Ball& ball) { return ball.lost; });
    balls.erase(removed, balls.end());
    if (balls.empty() && clearTimer < 0 && result == LevelOutcome::Playing) {
        loseLife();
    }
}

void Arena::Impl::fireLaser()
{
    if (paddle == nullptr) {
        return;
    }
    const float offset = paddleWidth * 0.5F - 11;
    const float y = PaddleY - PaddleHeight * 0.5F - 5;
    bullets.push_back(Bullet{NE::Vector2{paddleX - offset, y}});
    bullets.push_back(Bullet{NE::Vector2{paddleX + offset, y}});
    sounds.push_back(SoundId::Laser);
    spawnSparks(NE::Vector2{paddleX - offset, y}, NE::Color{1.0F, 0.5F, 0.9F, 1}, 2);
    spawnSparks(NE::Vector2{paddleX + offset, y}, NE::Color{1.0F, 0.5F, 0.9F, 1}, 2);
}

void Arena::Impl::updateBullets(float deltaTime)
{
    if (laserTimer <= 0) {
        bullets.clear();
        return;
    }
    laserCooldown -= deltaTime;
    if (laserCooldown <= 0 && paddle != nullptr) {
        fireLaser();
        laserCooldown += LaserInterval;
        if (laserCooldown <= 0) {
            laserCooldown = LaserInterval;
        }
    }

    for (Bullet& bullet : bullets) {
        bullet.position.y -= BulletSpeed * deltaTime;
        if (bullet.position.y < InteriorTop - 24) {
            bullet.dead = true;
            continue;
        }
        for (std::size_t index = 0; index < blockIds.size(); ++index) {
            const NE::ObjectId id = blockIds[index];
            BlockObject* block = dynamic_cast<BlockObject*>(scene.find(id));
            if (block == nullptr) {
                continue;
            }
            NE::Manifold manifold;
            if (!NE::collide(NE::CollisionShape{NE::Circle{bullet.position, BulletRadius}},
                    block->collider().worldShape(block->transform()), manifold)) {
                continue;
            }
            bullet.dead = true;
            if (block->isAnchor()) {
                sounds.push_back(SoundId::BlockHit);
                spawnSparks(bullet.position, assets.blocks[blockVisualIndex(BlockKind::Anchor)].glow, 3);
            } else {
                damageBlock(id, 1, true);
                resolveExplosions();
            }
            break;
        }
    }
    const auto removed = std::remove_if(bullets.begin(), bullets.end(),
        [](const Bullet& bullet) { return bullet.dead; });
    bullets.erase(removed, bullets.end());
}

UpgradeKind Arena::Impl::chooseUpgrade()
{
    constexpr std::array<int, UpgradeKindCount> Weights{24, 20, 18, 15, 13, 10};
    int roll = static_cast<int>(rng() % 100);
    for (int index = 0; index < UpgradeKindCount; ++index) {
        roll -= Weights[static_cast<std::size_t>(index)];
        if (roll < 0) {
            return static_cast<UpgradeKind>(index);
        }
    }
    return UpgradeKind::Wide;
}

void Arena::Impl::spawnUpgrade(UpgradeKind kind, NE::Vector2 position)
{
    auto upgrade = std::make_unique<UpgradeObject>(kind, assets.upgrades[upgradeVisualIndex(kind)]);
    const float x = std::clamp(position.x, InteriorLeft + 24, InteriorRight - 24);
    upgrade->transform().position = NE::Vector2{x, position.y + 4};
    upgrade->body().velocity = NE::Vector2{(randomUnit() - 0.5F) * 70.0F, 30};
    scene.add(std::move(upgrade));
    sounds.push_back(SoundId::Drop);
}

void Arena::Impl::collectUpgrade(UpgradeKind kind, NE::Vector2 position)
{
    sounds.push_back(SoundId::PowerUp);
    trauma = std::min(1.0F, trauma + 0.04F);
    spawnSparks(position, upgradeColor(kind), 10);

    switch (kind) {
    case UpgradeKind::Wide:
        wideTimer = std::min(MaximumEffectSeconds, wideTimer + EffectWideSeconds);
        break;
    case UpgradeKind::Laser:
        laserTimer = std::min(MaximumEffectSeconds, laserTimer + EffectLaserSeconds);
        laserCooldown = std::min(laserCooldown, 0.06F);
        break;
    case UpgradeKind::Slow:
        if (!slowActive) {
            slowActive = true;
            for (Ball& ball : balls) {
                if (!ball.attached) {
                    ball.velocity *= SlowScale;
                }
            }
        }
        slowTimer = std::min(MaximumEffectSeconds, slowTimer + EffectSlowSeconds);
        break;
    case UpgradeKind::Shield:
        shieldTimer = std::min(MaximumEffectSeconds, shieldTimer + EffectShieldSeconds);
        break;
    case UpgradeKind::Multiball: {
        if (balls.empty()) {
            totalScore += 500;
            break;
        }
        if (balls.front().attached) {
            launchAttached();
        }
        const int available = MaximumBalls - static_cast<int>(balls.size());
        if (available < 2) {
            totalScore += 500;
            addPopup(balls.front().position, 500, upgradeColor(kind));
            break;
        }
        const Ball source = balls.front();
        const float baseAngle = std::atan2(source.velocity.y, source.velocity.x);
        const float speed = NE::length(source.velocity);
        for (int index = 0; index < 2; ++index) {
            const float offset = (index == 0 ? -0.42F : 0.42F) + (randomUnit() - 0.5F) * 0.10F;
            Ball extra = source;
            extra.attached = false;
            extra.lost = false;
            extra.position = source.position;
            extra.velocity = NE::Vector2{std::cos(baseAngle + offset), std::sin(baseAngle + offset)} * speed;
            balls.push_back(extra);
        }
        break;
    }
    case UpgradeKind::Life:
        if (lives < MaximumLives) {
            ++lives;
        } else {
            totalScore += 500;
        }
        break;
    case UpgradeKind::Count:
        break;
    }
}

void Arena::Impl::processContacts()
{
    if (paddleId == 0 || clearTimer >= 0) {
        return;
    }
    for (const NE::PhysicsContactEvent& event : scene.physics().contactEvents()) {
        if (event.phase != NE::ContactPhase::Begin || !event.contact.sensor) {
            continue;
        }
        const NE::ObjectId first = event.contact.first;
        const NE::ObjectId second = event.contact.second;
        if (first != paddleId && second != paddleId) {
            continue;
        }
        const NE::ObjectId otherId = first == paddleId ? second : first;
        UpgradeObject* upgrade = dynamic_cast<UpgradeObject*>(scene.find(otherId));
        if (upgrade == nullptr) {
            continue;
        }
        const UpgradeKind kind = upgrade->kind();
        const NE::Vector2 position = upgrade->transform().position;
        scene.destroy(otherId);
        collectUpgrade(kind, position);
    }
}

void Arena::Impl::removeMissedUpgrades()
{
    std::vector<NE::ObjectId> missed;
    for (NE::GameObject* object : scene.findByGroup("upgrade")) {
        if (object->transform().position.y > FieldBottom + 34) {
            missed.push_back(object->id());
        }
    }
    for (NE::ObjectId id : missed) {
        scene.destroy(id);
    }
}

void Arena::Impl::addParticle(const Particle& particle)
{
    particles.push_back(particle);
    if (particles.size() > static_cast<std::size_t>(MaximumParticles)) {
        particles.erase(particles.begin(), particles.begin() + 100);
    }
}

void Arena::Impl::addShockwave(NE::Vector2 center, float startRadius, float maximumRadius, float life,
    NE::Color color)
{
    shockwaves.push_back(Shockwave{center, startRadius, startRadius, maximumRadius, life, life, color});
    if (shockwaves.size() > 24) {
        shockwaves.erase(shockwaves.begin());
    }
}

void Arena::Impl::spawnBlockBurst(NE::Vector2 position, NE::Color color)
{
    addShockwave(position, 8, 36, 0.26F, color);
    for (int index = 0; index < 12; ++index) {
        const float angle = randomUnit() * NE::Pi * 2.0F;
        const float speed = 60.0F + randomUnit() * 260.0F;
        Particle particle;
        particle.position = position + NE::Vector2{(randomUnit() - 0.5F) * BlockWidth,
            (randomUnit() - 0.5F) * BlockHeight};
        particle.velocity = NE::Vector2{std::cos(angle), std::sin(angle)} * speed;
        particle.color = index % 3 == 0 ? lighten(color, 0.55F) : color;
        particle.maximumLife = 0.32F + randomUnit() * 0.42F;
        particle.life = particle.maximumLife;
        particle.size = 2.0F + randomUnit() * 3.5F;
        particle.gravity = 300;
        particle.drag = 2.6F;
        particle.rectangle = index % 2 == 0;
        particle.rotation = randomUnit() * NE::Pi * 2.0F;
        particle.angularVelocity = (randomUnit() - 0.5F) * 9.0F;
        addParticle(particle);
    }
}

void Arena::Impl::spawnExplosionBurst(NE::Vector2 position)
{
    const NE::Color fire{1.0F, 0.38F, 0.22F, 1};
    addShockwave(position, 14, ExplosionRadius, 0.38F, fire);
    addShockwave(position, 6, ExplosionRadius * 0.62F, 0.30F, NE::Color{1.0F, 0.86F, 0.44F, 1});
    for (int index = 0; index < 30; ++index) {
        const float angle = randomUnit() * NE::Pi * 2.0F;
        const float speed = 110.0F + randomUnit() * 390.0F;
        Particle particle;
        particle.position = position + NE::Vector2{(randomUnit() - 0.5F) * 34, (randomUnit() - 0.5F) * 26};
        particle.velocity = NE::Vector2{std::cos(angle), std::sin(angle)} * speed;
        particle.color = index % 4 == 0 ? NE::Color{1.0F, 0.92F, 0.68F, 1} : fire;
        particle.maximumLife = 0.35F + randomUnit() * 0.55F;
        particle.life = particle.maximumLife;
        particle.size = 2.2F + randomUnit() * 4.8F;
        particle.gravity = 210;
        particle.drag = 2.0F;
        particle.rectangle = index % 3 == 0;
        particle.rotation = randomUnit() * NE::Pi * 2.0F;
        particle.angularVelocity = (randomUnit() - 0.5F) * 12.0F;
        addParticle(particle);
    }
}

void Arena::Impl::spawnSparks(NE::Vector2 position, NE::Color color, int count)
{
    for (int index = 0; index < count; ++index) {
        const float angle = randomUnit() * NE::Pi * 2.0F;
        const float speed = 40.0F + randomUnit() * 150.0F;
        Particle particle;
        particle.position = position;
        particle.velocity = NE::Vector2{std::cos(angle), std::sin(angle)} * speed;
        particle.color = lighten(color, 0.35F);
        particle.maximumLife = 0.16F + randomUnit() * 0.22F;
        particle.life = particle.maximumLife;
        particle.size = 1.4F + randomUnit() * 1.8F;
        particle.gravity = 60;
        particle.drag = 4.0F;
        addParticle(particle);
    }
}

void Arena::Impl::addPopup(NE::Vector2 position, int points, NE::Color color)
{
    Popup popup;
    popup.position = position + NE::Vector2{0, -6};
    popup.text = "+" + std::to_string(points);
    popup.color = NE::Color{1.0F, 0.90F, 0.60F, 1};
    if (color.red > color.blue) {
        popup.color = NE::Color{1.0F, 0.82F, 0.48F, 1};
    } else {
        popup.color = NE::Color{0.74F, 0.96F, 1.0F, 1};
    }
    popup.maximumLife = 0.85F;
    popup.life = popup.maximumLife;
    popups.push_back(popup);
    if (popups.size() > 40) {
        popups.erase(popups.begin());
    }
}

void Arena::Impl::damageBlock(NE::ObjectId id, int amount, bool direct)
{
    BlockObject* block = dynamic_cast<BlockObject*>(scene.find(id));
    if (block == nullptr || block->isAnchor()) {
        return;
    }
    const BlockKind kind = block->kind();
    const NE::Vector2 position = block->transform().position;
    NE::Color color = assets.blocks[blockVisualIndex(kind)].glow;
    const bool destroyed = block->damage(amount);
    if (!destroyed) {
        int points = blockScore(kind);
        if (direct) {
            combo = std::min(combo + 1, 9);
            points *= combo;
        }
        totalScore += points;
        addPopup(position, points, color);
        sounds.push_back(SoundId::BlockHit);
        spawnSparks(position, color, 3);
        return;
    }

    int points = blockScore(kind);
    if (direct) {
        combo = std::min(combo + 1, 9);
        points *= combo;
    }
    totalScore += points;
    addPopup(position, points, color);
    sounds.push_back(SoundId::BlockBreak);
    spawnBlockBurst(position, color);
    trauma = std::min(1.0F, trauma + (kind == BlockKind::Explosive ? 0.24F : 0.07F));

    const auto found = std::find(blockIds.begin(), blockIds.end(), id);
    if (found != blockIds.end()) {
        blockIds.erase(found);
    }
    --remainingBlocks;
    scene.destroy(id);

    if (kind == BlockKind::Explosive) {
        pendingExplosions.push_back(position);
        if (randomUnit() < ExplosiveDropChance) {
            spawnUpgrade(chooseUpgrade(), position);
        }
    } else if (kind == BlockKind::Gift || randomUnit() < UpgradeDropChance) {
        spawnUpgrade(chooseUpgrade(), position);
    }

    if (remainingBlocks <= 0 && clearTimer < 0) {
        clearTimer = ClearDelay;
    }
}

void Arena::Impl::resolveExplosions()
{
    while (!pendingExplosions.empty()) {
        const NE::Vector2 center = pendingExplosions.front();
        pendingExplosions.pop_front();
        sounds.push_back(SoundId::Explode);
        spawnExplosionBurst(center);
        const std::vector<NE::ObjectId> snapshot = blockIds;
        for (NE::ObjectId id : snapshot) {
            BlockObject* block = dynamic_cast<BlockObject*>(scene.find(id));
            if (block == nullptr || block->isAnchor()) {
                continue;
            }
            if (NE::distance(block->transform().position, center) <= ExplosionRadius) {
                damageBlock(id, 1, false);
            }
        }
    }
}

void Arena::Impl::loseLife()
{
    if (result != LevelOutcome::Playing) {
        return;
    }
    if (clearTimer >= 0) {
        return;
    }
    combo = 0;
    wideTimer = 0;
    laserTimer = 0;
    laserCooldown = 0;
    slowTimer = 0;
    shieldTimer = 0;
    slowActive = false;
    bullets.clear();
    sounds.push_back(SoundId::BallLost);
    trauma = std::min(1.0F, trauma + 0.55F);

    std::vector<NE::ObjectId> upgrades;
    for (NE::GameObject* object : scene.findByGroup("upgrade")) {
        upgrades.push_back(object->id());
    }
    for (NE::ObjectId id : upgrades) {
        scene.destroy(id);
    }

    --lives;
    if (lives <= 0) {
        lives = 0;
        result = LevelOutcome::Lost;
        return;
    }
    if (paddle != nullptr) {
        paddle->setLaser(false);
    }
    respawnBall();
}

void Arena::Impl::finalizeClear()
{
    if (result != LevelOutcome::Playing) {
        return;
    }
    clearBonus = 1000 + lives * 250;
    totalScore += clearBonus;
    clearTimer = -1;
    result = LevelOutcome::Cleared;
    wideTimer = 0;
    laserTimer = 0;
    slowTimer = 0;
    shieldTimer = 0;
    slowActive = false;
    bullets.clear();
}

void Arena::Impl::updateEffects(float deltaTime)
{
    for (Particle& particle : particles) {
        particle.life -= deltaTime;
        particle.velocity.y += particle.gravity * deltaTime;
        particle.velocity *= 1.0F / (1.0F + particle.drag * deltaTime);
        particle.position += particle.velocity * deltaTime;
        particle.rotation += particle.angularVelocity * deltaTime;
    }
    particles.erase(std::remove_if(particles.begin(), particles.end(),
        [](const Particle& particle) { return particle.life <= 0; }), particles.end());

    for (Shockwave& wave : shockwaves) {
        wave.life -= deltaTime;
        const float progress = 1.0F - std::clamp(wave.life / wave.maximumLife, 0.0F, 1.0F);
        wave.radius = wave.startRadius + (wave.maximumRadius - wave.startRadius) * progress;
    }
    shockwaves.erase(std::remove_if(shockwaves.begin(), shockwaves.end(),
        [](const Shockwave& wave) { return wave.life <= 0; }), shockwaves.end());

    for (Popup& popup : popups) {
        popup.life -= deltaTime;
        popup.position.y -= 34.0F * deltaTime;
    }
    popups.erase(std::remove_if(popups.begin(), popups.end(),
        [](const Popup& popup) { return popup.life <= 0; }), popups.end());
}

void Arena::Impl::update(float deltaTime)
{
    if (deltaTime <= 0 || result != LevelOutcome::Playing) {
        return;
    }
    elapsed += deltaTime;
    updateTimers(deltaTime);
    if (clearTimer < 0) {
        updatePaddle(deltaTime);
    } else if (paddle != nullptr) {
        paddle->transform().position.x = paddleX;
        paddle->setWidth(paddleWidth);
        paddle->setLaser(false);
    }

    scene.update(deltaTime);
    if (clearTimer < 0) {
        processContacts();
        removeMissedUpgrades();
        updateBullets(deltaTime);
        updateBalls(deltaTime);
    }
    updateEffects(deltaTime);

    if (clearTimer >= 0) {
        clearTimer -= deltaTime;
        if (clearTimer <= 0) {
            finalizeClear();
        }
    }
    trauma = std::max(0.0F, trauma - deltaTime * 2.4F);
    launchRequested = false;
}

void Arena::Impl::drawFieldFrame(NE::Renderer2D& renderer) const
{
    const NE::Color cyan{0.32F, 0.82F, 0.98F, 1};
    NE::DrawOptions glow;
    glow.color = NE::Color{cyan.red, cyan.green, cyan.blue, 0.13F};
    glow.layer = 1;
    glow.order = -20;
    renderer.drawRectangle(NE::Rect{FieldLeft - 5, FieldTop - 5, FieldRight - FieldLeft + 10, 10}, glow);
    renderer.drawRectangle(NE::Rect{FieldLeft - 5, FieldBottom - 5, FieldRight - FieldLeft + 10, 10}, glow);
    renderer.drawRectangle(NE::Rect{FieldLeft - 5, FieldTop - 5, 10, FieldBottom - FieldTop + 10}, glow);
    renderer.drawRectangle(NE::Rect{FieldRight - 5, FieldTop - 5, 10, FieldBottom - FieldTop + 10}, glow);

    NE::DrawOptions edge;
    edge.color = NE::Color{cyan.red, cyan.green, cyan.blue, 0.46F};
    edge.layer = 1;
    edge.order = -15;
    renderer.drawRectangle(NE::Rect{FieldLeft, FieldTop, FieldRight - FieldLeft, 1}, edge);
    renderer.drawRectangle(NE::Rect{FieldLeft, FieldBottom - 1, FieldRight - FieldLeft, 1}, edge);
    renderer.drawRectangle(NE::Rect{FieldLeft, FieldTop, 1, FieldBottom - FieldTop}, edge);
    renderer.drawRectangle(NE::Rect{FieldRight - 1, FieldTop, 1, FieldBottom - FieldTop}, edge);

    NE::DrawOptions corner;
    corner.color = NE::Color{0.72F, 0.96F, 1.0F, 0.88F};
    corner.layer = 1;
    corner.order = -10;
    constexpr float length = 22;
    constexpr float thickness = 2;
    renderer.drawRectangle(NE::Rect{FieldLeft - 3, FieldTop - 3, length, thickness}, corner);
    renderer.drawRectangle(NE::Rect{FieldLeft - 3, FieldTop - 3, thickness, length}, corner);
    renderer.drawRectangle(NE::Rect{FieldRight - length + 3, FieldTop - 3, length, thickness}, corner);
    renderer.drawRectangle(NE::Rect{FieldRight - thickness + 3, FieldTop - 3, thickness, length}, corner);
    renderer.drawRectangle(NE::Rect{FieldLeft - 3, FieldBottom - thickness + 3, length, thickness}, corner);
    renderer.drawRectangle(NE::Rect{FieldLeft - 3, FieldBottom - length + 3, thickness, length}, corner);
    renderer.drawRectangle(NE::Rect{FieldRight - length + 3, FieldBottom - thickness + 3, length, thickness}, corner);
    renderer.drawRectangle(NE::Rect{FieldRight - thickness + 3, FieldBottom - length + 3, thickness, length}, corner);
}

void Arena::Impl::drawBalls(NE::Renderer2D& renderer) const
{
    for (const Ball& ball : balls) {
        const NE::Vector2 center = ball.position;
        const float speed = NE::length(ball.velocity);
        if (!ball.attached && speed > 1) {
            const NE::Vector2 direction = ball.velocity / speed;
            for (int ghost = 1; ghost <= 4; ++ghost) {
                NE::DrawOptions options;
                options.color = NE::Color{0.36F, 0.82F, 1.0F, 0.14F / static_cast<float>(ghost)};
                options.layer = 6;
                options.order = -4 + static_cast<float>(ghost);
                renderer.drawCircle(NE::Circle{center - direction * (static_cast<float>(ghost) * 11),
                    BallRadius * (1.0F - 0.10F * static_cast<float>(ghost))}, options, NE::ShapeFill::Filled, 20);
            }
        }
        NE::DrawOptions glow;
        glow.color = NE::Color{0.36F, 0.86F, 1.0F, 0.10F};
        glow.layer = 6;
        glow.order = 0;
        renderer.drawCircle(NE::Circle{center, BallRadius * 2.8F}, glow, NE::ShapeFill::Filled, 24);
        glow.color = NE::Color{0.56F, 0.94F, 1.0F, 0.17F};
        renderer.drawCircle(NE::Circle{center, BallRadius * 1.65F}, glow, NE::ShapeFill::Filled, 24);

        NE::DrawOptions core;
        core.color = NE::Color{0.84F, 0.98F, 1.0F, 1};
        core.layer = 7;
        core.order = 0;
        renderer.drawCircle(NE::Circle{center, BallRadius}, core, NE::ShapeFill::Filled, 24);
        core.color = NE::Color{0.32F, 0.82F, 1.0F, 0.9F};
        core.layer = 7;
        core.order = 1;
        renderer.drawCircle(NE::Circle{center, BallRadius + 1}, core, NE::ShapeFill::Outline, 24);
        core.color = NE::Color{1.0F, 1.0F, 1.0F, 0.9F};
        core.layer = 7;
        core.order = 2;
        renderer.drawCircle(NE::Circle{center + NE::Vector2{-2.1F, -2.2F}, 2.2F}, core, NE::ShapeFill::Filled, 12);
    }

    bool waiting = false;
    NE::Vector2 source;
    for (const Ball& ball : balls) {
        if (ball.attached) {
            waiting = true;
            source = ball.position;
            break;
        }
    }
    if (waiting) {
        for (int index = 0; index < 4; ++index) {
            const float distance = 30.0F + static_cast<float>(index) * 17.0F;
            NE::DrawOptions dot;
            dot.color = NE::Color{0.50F, 0.92F, 1.0F, 0.42F - static_cast<float>(index) * 0.09F};
            dot.layer = 6;
            dot.order = 5;
            renderer.drawCircle(NE::Circle{source + NE::Vector2{0, -distance}, 2.6F}, dot,
                NE::ShapeFill::Filled, 14);
        }
    }
}

void Arena::Impl::drawBullets(NE::Renderer2D& renderer) const
{
    for (const Bullet& bullet : bullets) {
        NE::DrawOptions glow;
        glow.color = NE::Color{1.0F, 0.36F, 0.86F, 0.26F};
        glow.layer = 6;
        glow.order = 0;
        renderer.drawCircle(NE::Circle{bullet.position, 7}, glow, NE::ShapeFill::Filled, 16);
        NE::DrawOptions line;
        line.color = NE::Color{1.0F, 0.70F, 0.96F, 0.92F};
        line.layer = 6;
        line.order = 1;
        line.lineWidth = 2;
        renderer.drawLine(bullet.position, bullet.position + NE::Vector2{0, -18}, line);
        line.color = NE::Color{1.0F, 0.96F, 1.0F, 1};
        renderer.drawCircle(NE::Circle{bullet.position, 2.6F}, line, NE::ShapeFill::Filled, 12);
    }
}

void Arena::Impl::drawShield(NE::Renderer2D& renderer) const
{
    if (shieldTimer <= 0) {
        return;
    }
    const float pulse = 0.62F + 0.24F * std::sin(elapsed * 6.0F);
    const float left = InteriorLeft + 8;
    const float right = InteriorRight - 8;
    NE::DrawOptions glow;
    glow.color = NE::Color{0.36F, 1.0F, 0.78F, 0.07F + 0.05F * pulse};
    glow.layer = 3;
    glow.order = 0;
    renderer.drawRectangle(NE::Rect{left, InteriorBottom - 10, right - left, 15}, glow);
    NE::DrawOptions line;
    line.color = NE::Color{0.50F, 1.0F, 0.82F, 0.48F + 0.30F * pulse};
    line.layer = 3;
    line.order = 1;
    renderer.drawRectangle(NE::Rect{left, InteriorBottom - 4, right - left, 2}, line);
    for (float x = left + 4; x < right; x += 54) {
        line.color = NE::Color{0.78F, 1.0F, 0.92F, 0.34F};
        renderer.drawRectangle(NE::Rect{x, InteriorBottom - 7, 2, 5}, line);
    }
}

void Arena::Impl::drawEffects(NE::Renderer2D& renderer) const
{
    for (const Shockwave& wave : shockwaves) {
        const float alpha = std::clamp(wave.life / wave.maximumLife, 0.0F, 1.0F);
        NE::DrawOptions options;
        options.color = NE::Color{wave.color.red, wave.color.green, wave.color.blue, alpha * 0.62F};
        options.layer = 8;
        options.order = 0;
        options.lineWidth = 2;
        renderer.drawCircle(NE::Circle{wave.center, wave.radius}, options, NE::ShapeFill::Outline, 36);
    }
    for (const Particle& particle : particles) {
        const float alpha = std::clamp(particle.life / particle.maximumLife, 0.0F, 1.0F);
        NE::DrawOptions options;
        options.color = particle.color;
        options.color.alpha *= alpha;
        options.layer = 8;
        options.order = alpha;
        if (particle.rectangle) {
            const float cosine = std::cos(particle.rotation);
            const float sine = std::sin(particle.rotation);
            options.transform = NE::Affine2{cosine, -sine, particle.position.x, sine, cosine,
                particle.position.y};
            const float half = particle.size * (0.45F + 0.55F * alpha);
            renderer.drawRectangle(NE::Rect{-half, -half, half * 2, half * 2}, options);
        } else {
            renderer.drawCircle(NE::Circle{particle.position, particle.size * (0.35F + 0.65F * alpha)},
                options, NE::ShapeFill::Filled, 12);
        }
    }
    for (const Popup& popup : popups) {
        const float alpha = std::clamp(popup.life / popup.maximumLife, 0.0F, 1.0F);
        NE::DrawOptions options;
        options.color = popup.color;
        options.color.alpha *= alpha;
        options.layer = 9;
        renderer.drawDebugText(popup.text, popup.position, options, 1.5F, NE::TextAlignment::Center);
    }
}

void Arena::Impl::draw(NE::Renderer2D& renderer) const
{
    NE::DrawOptions background;
    background.layer = 0;
    renderer.drawTexture(assets.field, NE::Rect{FieldLeft, FieldTop, FieldRight - FieldLeft, FieldBottom - FieldTop},
        background);
    drawFieldFrame(renderer);
    scene.draw(renderer);
    drawShield(renderer);
    drawBullets(renderer);
    drawBalls(renderer);
    drawEffects(renderer);
}

Arena::Arena(const Assets& assets)
    : impl(std::make_unique<Impl>(assets))
{
}

Arena::~Arena() = default;

void Arena::startLevel(const LevelData& level, int lives, int score, std::uint32_t seed)
{
    impl->start(level, lives, score, seed);
}

void Arena::update(float deltaTime)
{
    impl->update(deltaTime);
}

void Arena::setPointerTarget(float worldX, bool active)
{
    impl->pointerX = worldX;
    impl->pointerActive = active;
}

void Arena::setKeyboardAxis(float axis)
{
    impl->keyboardAxis = std::clamp(axis, -1.0F, 1.0F);
    if (impl->keyboardAxis != 0) {
        impl->pointerActive = false;
    }
}

void Arena::requestLaunch()
{
    impl->launchRequested = true;
}

void Arena::draw(NeuexpEngine::Renderer2D& renderer) const
{
    impl->draw(renderer);
}

LevelOutcome Arena::outcome() const
{
    return impl->result;
}

const LevelData& Arena::level() const
{
    return impl->level;
}

int Arena::score() const
{
    return impl->totalScore;
}

int Arena::levelScore() const
{
    return impl->totalScore - impl->levelStartScore;
}

int Arena::clearBonus() const
{
    return impl->clearBonus;
}

int Arena::lives() const
{
    return impl->lives;
}

int Arena::combo() const
{
    return impl->combo;
}

int Arena::blocksTotal() const
{
    return impl->totalBlocks;
}

int Arena::blocksRemaining() const
{
    return impl->remainingBlocks;
}

float Arena::effectRemaining(UpgradeKind kind) const
{
    switch (kind) {
    case UpgradeKind::Wide:
        return impl->wideTimer;
    case UpgradeKind::Laser:
        return impl->laserTimer;
    case UpgradeKind::Slow:
        return impl->slowTimer;
    case UpgradeKind::Shield:
        return impl->shieldTimer;
    case UpgradeKind::Multiball:
    case UpgradeKind::Life:
    case UpgradeKind::Count:
        return 0;
    }
    return 0;
}

bool Arena::waitingForLaunch() const
{
    for (const Ball& ball : impl->balls) {
        if (ball.attached) {
            return true;
        }
    }
    return false;
}

float Arena::shakeTrauma() const
{
    return impl->trauma;
}

std::vector<SoundId> Arena::takeSounds()
{
    std::vector<SoundId> result = std::move(impl->sounds);
    impl->sounds.clear();
    return result;
}
}
