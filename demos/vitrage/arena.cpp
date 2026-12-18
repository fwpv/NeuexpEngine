#include "arena.h"
#include "arena_objects.h"
#include "arena_view.h"
#include "collision/query.h"
#include "effects.h"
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
#include <utility>
#include <vector>

namespace Vitrage
{
namespace NE = NeuexpEngine;

namespace
{
constexpr float LaserInterval = 0.34F;
constexpr float BulletRadius = 3.5F;
constexpr float BulletSpeed = 900;
constexpr float ClearDelay = 0.85F;
constexpr float UpgradeDropChance = 0.12F;
constexpr float ExplosiveDropChance = 0.30F;
constexpr int MaximumBalls = 6;
constexpr NE::Color Vermilion{Theme::Vermilion};
using Theme::Plum;
using BlockSnapshot = std::vector<NE::GameObject*>;
}

struct Arena::Impl
{
    explicit Impl(const Assets& resources)
        : assets(resources)
    {
    }

    void start(const LevelData& data, int startLives, int startScore, std::uint32_t seed);
    void update(float deltaTime);
    void setTextureFilter(NE::TextureFilter filter);

    void updateTimers(float deltaTime);
    bool bouncePaddle(Ball& ball);
    void bounceBlocks(Ball& ball, const BlockSnapshot& blocks);
    void bounceWalls(Ball& ball);
    void updateBalls(float deltaTime, const BlockSnapshot& blocks);
    void updateBullets(float deltaTime, const BlockSnapshot& blocks);
    void processContacts();
    void removeMissedUpgrades();
    void collectUpgrade(UpgradeKind kind, NE::Vector2 position);
    void spawnUpgrade(UpgradeKind kind, NE::Vector2 position);
    UpgradeKind chooseUpgrade();
    void damageBlock(BlockObject& block, bool direct);
    void resolveExplosions();
    void loseLife();
    void finalizeClear();
    void respawnBall();
    void launchAttached();
    void fireLaser();
    float currentBallSpeed() const;
    float randomUnit();
    NE::Vector2 attachedBallPosition() const;
    float paddleCenterX() const;
    float paddleWidthValue() const;
    void clearTimedEffects();

    void draw(NE::Renderer2D& renderer) const;

    const Assets& assets;
    NE::Scene scene;
    PaddleObject* paddle = nullptr;
    std::vector<Ball> balls;
    std::vector<Bullet> bullets;
    Effects effects;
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
    bool launchRequested = false;

    std::mt19937 rng{2026};
    std::uniform_real_distribution<float> unit{0.0F, 1.0F};
};

float Arena::Impl::randomUnit()
{
    return unit(rng);
}

NE::Vector2 Arena::Impl::attachedBallPosition() const
{
    return NE::Vector2{paddleCenterX(), PaddleY - PaddleHeight * 0.5F - BallRadius - 1.0F};
}

float Arena::Impl::paddleCenterX() const
{
    return paddle != nullptr ? paddle->transform().position.x : (InteriorLeft + InteriorRight) * 0.5F;
}

float Arena::Impl::paddleWidthValue() const
{
    return paddle != nullptr ? paddle->widthValue() : PaddleBaseWidth;
}

void Arena::Impl::clearTimedEffects()
{
    wideTimer = 0;
    laserTimer = 0;
    laserCooldown = 0;
    slowTimer = 0;
    shieldTimer = 0;
    shieldSoundCooldown = 0;
    bullets.clear();
}

float Arena::Impl::currentBallSpeed() const
{
    const int destroyed = totalBlocks - remainingBlocks;
    const float speed = std::min(MaxBallSpeed, level.ballSpeed + static_cast<float>(destroyed) * 3.0F);
    return speed * (slowTimer > 0 ? SlowScale : 1.0F);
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
    clearTimedEffects();
    launchRequested = false;

    scene.clear();
    scene.physics().gravity = NE::Vector2{0, 520};
    effects.reset(seed);
    pendingExplosions.clear();
    sounds.clear();
    paddle = nullptr;

    for (const LevelBlock& cell : level.blocks) {
        auto block = std::make_unique<BlockObject>(cell.kind, assets.blocks[blockVisualIndex(cell.kind)]);
        block->setPose(NE::Vector2{
            BlockGridLeft + static_cast<float>(cell.column) * BlockCellWidth + BlockCellWidth * 0.5F,
            BlockGridTop + static_cast<float>(cell.row) * BlockCellHeight + BlockCellHeight * 0.5F});
        scene.add(std::move(block));
        if (blockIsDestructible(cell.kind)) {
            ++totalBlocks;
            ++remainingBlocks;
        }
    }

    auto paddleObject = std::make_unique<PaddleObject>();
    paddle = paddleObject.get();
    scene.add(std::move(paddleObject));
    respawnBall();
}

void Arena::Impl::setTextureFilter(NE::TextureFilter filter)
{
    for (NE::GameObject* object : scene.findByGroup(BlockObject::Group)) {
        static_cast<BlockObject&>(*object).setFilter(filter);
    }
    for (NE::GameObject* object : scene.findByGroup("upgrade")) {
        if (auto* upgrade = dynamic_cast<UpgradeObject*>(object)) {
            upgrade->setFilter(filter);
        }
    }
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
            ball.position = attachedBallPosition();
            ball.attached = false;
            ball.velocity = NE::Vector2{0, -currentBallSpeed()};
        }
    }
}

void Arena::Impl::updateTimers(float deltaTime)
{
    wideTimer = std::max(0.0F, wideTimer - deltaTime);
    laserTimer = std::max(0.0F, laserTimer - deltaTime);
    shieldTimer = std::max(0.0F, shieldTimer - deltaTime);
    shieldSoundCooldown = std::max(0.0F, shieldSoundCooldown - deltaTime);
    if (slowTimer > 0) {
        slowTimer = std::max(0.0F, slowTimer - deltaTime);
        if (slowTimer <= 0) {
            const float inverse = 1.0F / SlowScale;
            for (Ball& ball : balls) {
                if (!ball.attached) {
                    ball.velocity *= inverse;
                }
            }
        }
    }
    if (laserTimer <= 0) {
        laserCooldown = 0;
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
        effects.spawnSparks(NE::Vector2{ball.position.x, InteriorBottom - 2}, NE::Color{0.14F, 0.58F, 0.48F, 1}, 4);
        return;
    }
    ball.lost = true;
}

bool Arena::Impl::bouncePaddle(Ball& ball)
{
    if (paddle == nullptr) {
        return false;
    }
    NE::Manifold manifold;
    if (!ball.bounce(*paddle, manifold)) {
        return false;
    }
    if (manifold.normal.y > 0.35F) {
        // Верхняя грань: угол зависит от точки удара и движения платформы.
        const float offset = std::clamp((ball.position.x - paddleCenterX()) / (paddleWidthValue() * 0.5F),
            -1.0F, 1.0F);
        const float influence = std::clamp(paddle->velocityX() / 1600.0F, -0.22F, 0.22F);
        const float angle = std::clamp(offset * NE::degreesToRadians(62.0F) + influence,
            -1.15F, 1.15F);
        ball.velocity = NE::Vector2{std::sin(angle), -std::cos(angle)} * currentBallSpeed();
        ball.position.y = std::min(ball.position.y, PaddleY - PaddleHeight * 0.5F - BallRadius - 0.2F);
    }
    combo = 0;
    paddle->pulse();
    sounds.push_back(SoundId::Paddle);
    trauma = std::min(1.0F, trauma + 0.025F);
    effects.spawnSparks(NE::Vector2{ball.position.x, PaddleY - PaddleHeight * 0.5F}, Vermilion, 4);
    return true;
}

void Arena::Impl::bounceBlocks(Ball& ball, const BlockSnapshot& blocks)
{
    for (NE::GameObject* object : blocks) {
        auto& block = static_cast<BlockObject&>(*object);
        NE::Manifold manifold;
        if (block.destroyed() || !ball.bounce(block, manifold)) {
            continue;
        }
        if (block.isAnchor()) {
            sounds.push_back(SoundId::BlockHit);
            effects.spawnSparks(block.transform().position, assets.blocks[blockVisualIndex(BlockKind::Anchor)].glow, 4);
        } else {
            damageBlock(block, true);
        }
        return;
    }
}

void Arena::Impl::updateBalls(float deltaTime, const BlockSnapshot& blocks)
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
            if (!bouncePaddle(ball)) {
                bounceBlocks(ball, blocks);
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
    const float centerX = paddleCenterX();
    const float offset = paddleWidthValue() * 0.5F - 11;
    const float y = PaddleY - PaddleHeight * 0.5F - 5;
    bullets.push_back(Bullet{NE::Vector2{centerX - offset, y}});
    bullets.push_back(Bullet{NE::Vector2{centerX + offset, y}});
    sounds.push_back(SoundId::Laser);
    effects.spawnSparks(NE::Vector2{centerX - offset, y}, Plum, 2);
    effects.spawnSparks(NE::Vector2{centerX + offset, y}, Plum, 2);
}

void Arena::Impl::updateBullets(float deltaTime, const BlockSnapshot& blocks)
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
        for (NE::GameObject* object : blocks) {
            auto& block = static_cast<BlockObject&>(*object);
            if (block.destroyed() || !NE::overlaps(NE::CollisionShape{NE::Circle{bullet.position, BulletRadius}},
                    block.collider().worldShape(block.transform()))) {
                continue;
            }
            bullet.dead = true;
            if (block.isAnchor()) {
                sounds.push_back(SoundId::BlockHit);
                effects.spawnSparks(bullet.position, assets.blocks[blockVisualIndex(BlockKind::Anchor)].glow, 3);
            } else {
                damageBlock(block, true);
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
    const float x = std::clamp(position.x, InteriorLeft + 24, InteriorRight - 24);
    const NE::Vector2 velocity{(randomUnit() - 0.5F) * 70.0F, 30};
    auto upgrade = std::make_unique<UpgradeObject>(kind, assets.upgrades[upgradeVisualIndex(kind)], velocity);
    upgrade->setPose(NE::Vector2{x, position.y + 4});
    scene.add(std::move(upgrade));
    sounds.push_back(SoundId::Drop);
}

void Arena::Impl::collectUpgrade(UpgradeKind kind, NE::Vector2 position)
{
    sounds.push_back(SoundId::PowerUp);
    trauma = std::min(1.0F, trauma + 0.04F);
    effects.spawnSparks(position, upgradeColor(kind), 10);

    switch (kind) {
    case UpgradeKind::Wide:
        wideTimer = std::min(MaximumEffectSeconds, wideTimer + EffectWideSeconds);
        break;
    case UpgradeKind::Laser:
        laserTimer = std::min(MaximumEffectSeconds, laserTimer + EffectLaserSeconds);
        laserCooldown = std::min(laserCooldown, 0.06F);
        break;
    case UpgradeKind::Slow:
        if (slowTimer <= 0) {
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
            effects.addPopup(balls.front().position, 500, upgradeColor(kind));
            break;
        }
        const Ball source = balls.front();
        for (int index = 0; index < 2; ++index) {
            const float offset = (index == 0 ? -0.42F : 0.42F) + (randomUnit() - 0.5F) * 0.10F;
            Ball extra = source;
            extra.attached = false;
            extra.lost = false;
            extra.position = source.position;
            extra.velocity = NE::rotated(source.velocity, offset);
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
    if (paddle == nullptr || clearTimer >= 0) {
        return;
    }
    const NE::ObjectId paddleId = paddle->id();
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
    for (NE::GameObject* object : scene.findByGroup("upgrade")) {
        if (object->transform().position.y > FieldBottom + 34) {
            scene.destroy(object->id());
        }
    }
}

void Arena::Impl::damageBlock(BlockObject& block, bool direct)
{
    const BlockKind kind = block.kind();
    const NE::Vector2 position = block.transform().position;
    const NE::Color color = assets.blocks[blockVisualIndex(kind)].glow;
    block.hit();
    int points = blockScore(kind);
    if (direct) {
        combo = std::min(combo + 1, 9);
        points *= combo;
    }
    totalScore += points;
    effects.addPopup(position, points, color);
    if (!block.destroyed()) {
        sounds.push_back(SoundId::BlockHit);
        effects.spawnSparks(position, color, 3);
        return;
    }

    sounds.push_back(SoundId::BlockBreak);
    effects.spawnBlockBurst(position, color);
    trauma = std::min(1.0F, trauma + (kind == BlockKind::Explosive ? 0.24F : 0.07F));

    scene.destroy(block.id());
    --remainingBlocks;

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
    if (direct && kind == BlockKind::Explosive) {
        resolveExplosions();
    }
}

void Arena::Impl::resolveExplosions()
{
    // Очередь разрывает цепочку взрывов: новые взрывы добавляются в неё
    // во время обхода и обрабатываются следующими проходами.
    while (!pendingExplosions.empty()) {
        const NE::Vector2 center = pendingExplosions.front();
        pendingExplosions.pop_front();
        sounds.push_back(SoundId::Explode);
        effects.spawnExplosionBurst(center);
        for (NE::GameObject* object : scene.findByGroup(BlockObject::Group)) {
            auto& block = static_cast<BlockObject&>(*object);
            if (!block.isAnchor() && NE::distance(block.transform().position, center) <= ExplosionRadius) {
                damageBlock(block, false);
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
    clearTimedEffects();
    sounds.push_back(SoundId::BallLost);
    trauma = std::min(1.0F, trauma + 0.55F);

    for (NE::GameObject* object : scene.findByGroup("upgrade")) {
        scene.destroy(object->id());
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
    clearTimedEffects();
    if (paddle != nullptr) {
        paddle->setLaser(false);
    }
}

void Arena::Impl::update(float deltaTime)
{
    if (deltaTime <= 0 || result != LevelOutcome::Playing) {
        return;
    }
    elapsed += deltaTime;
    updateTimers(deltaTime);
    if (paddle != nullptr) {
        if (clearTimer < 0) {
            paddle->move(deltaTime, wideTimer > 0);
        }
        paddle->setLaser(clearTimer < 0 && laserTimer > 0);
    }

    scene.update(deltaTime);
    if (clearTimer < 0) {
        processContacts();
        removeMissedUpgrades();
        // Scene освобождает удалённые объекты при следующем update. До него
        // выстрелы и шары пропускают уже разбитые блоки одного снимка.
        const auto blocks = scene.findByGroup(BlockObject::Group);
        updateBullets(deltaTime, blocks);
        updateBalls(deltaTime, blocks);
    }
    effects.update(deltaTime);

    if (clearTimer >= 0) {
        clearTimer -= deltaTime;
        if (clearTimer <= 0) {
            finalizeClear();
        }
    }
    trauma = std::max(0.0F, trauma - deltaTime * 2.4F);
    launchRequested = false;
}

void Arena::Impl::draw(NE::Renderer2D& renderer) const
{
    NE::DrawOptions background;
    background.layer = 0;
    renderer.drawTexture(assets.field, NE::Rect{FieldLeft, FieldTop, FieldRight - FieldLeft, FieldBottom - FieldTop},
        background);
    drawFieldFrame(renderer);
    scene.draw(renderer);
    if (shieldTimer > 0) {
        drawShield(renderer, elapsed);
    }
    drawBullets(renderer, bullets);
    drawBalls(renderer, balls);
    effects.draw(renderer);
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
    if (impl->paddle != nullptr) {
        impl->paddle->setPointerTarget(worldX, active);
    }
}

void Arena::setKeyboardAxis(float axis)
{
    if (impl->paddle != nullptr) {
        impl->paddle->setKeyboardAxis(axis);
    }
}

void Arena::requestLaunch()
{
    impl->launchRequested = true;
}

void Arena::setTextureFilter(NeuexpEngine::TextureFilter filter)
{
    impl->setTextureFilter(filter);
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
