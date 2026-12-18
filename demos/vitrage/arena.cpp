#include "arena.h"
#include "arena_objects.h"
#include "audio.h"
#include "collision/query.h"
#include "effects.h"
#include "field.h"
#include "graphics/renderer.h"
#include "level.h"
#include "scene/object.h"
#include "scene/scene.h"
#include "theme.h"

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
}

Arena::Arena(const Assets& resources)
    : assets(resources)
{
}

float Arena::randomUnit()
{
    return unit(rng);
}

NE::Vector2 Arena::attachedBallPosition() const
{
    return NE::Vector2{paddleCenterX(), PaddleY - PaddleHeight * 0.5F - BallRadius - 1.0F};
}

float Arena::paddleCenterX() const
{
    return paddle != nullptr ? paddle->transform().position.x : (InteriorLeft + InteriorRight) * 0.5F;
}

float Arena::paddleWidthValue() const
{
    return paddle != nullptr ? paddle->widthValue() : PaddleBaseWidth;
}

void Arena::clearTimedEffects()
{
    wideTimer = 0;
    laserTimer = 0;
    laserCooldown = 0;
    slowTimer = 0;
    shieldTimer = 0;
    shieldSoundCooldown = 0;
    bullets.clear();
}

float Arena::currentBallSpeed() const
{
    const int destroyed = totalBlocks - remainingBlocks;
    const float speed = std::min(MaxBallSpeed, currentLevel.ballSpeed + static_cast<float>(destroyed) * 3.0F);
    return speed * (slowTimer > 0 ? SlowScale : 1.0F);
}

void Arena::startLevel(const LevelData& data, int startLives, int startScore, std::uint32_t seed)
{
    currentLevel = data;
    rng.seed(seed);
    result = LevelOutcome::Playing;
    levelStartScore = startScore;
    totalScore = startScore;
    completionBonus = 0;
    remainingLives = std::clamp(startLives, 1, MaximumLives);
    totalBlocks = 0;
    remainingBlocks = 0;
    hitCombo = 0;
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

    for (const LevelBlock& cell : currentLevel.blocks) {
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

void Arena::setTextureFilter(NE::TextureFilter filter)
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

void Arena::respawnBall()
{
    balls.clear();
    Ball ball;
    ball.position = attachedBallPosition();
    ball.attached = true;
    balls.push_back(ball);
    hitCombo = 0;
}

void Arena::launchAttached()
{
    for (Ball& ball : balls) {
        if (ball.attached) {
            ball.position = attachedBallPosition();
            ball.attached = false;
            ball.velocity = NE::Vector2{0, -currentBallSpeed()};
        }
    }
}

void Arena::updateTimers(float deltaTime)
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

void Arena::bounceWalls(Ball& ball)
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

bool Arena::bouncePaddle(Ball& ball)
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
    hitCombo = 0;
    paddle->pulse();
    sounds.push_back(SoundId::Paddle);
    trauma = std::min(1.0F, trauma + 0.025F);
    effects.spawnSparks(NE::Vector2{ball.position.x, PaddleY - PaddleHeight * 0.5F}, Vermilion, 4);
    return true;
}

void Arena::bounceBlocks(Ball& ball, const BlockSnapshot& blocks)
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

void Arena::updateBalls(float deltaTime, const BlockSnapshot& blocks)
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

void Arena::fireLaser()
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

void Arena::updateBullets(float deltaTime, const BlockSnapshot& blocks)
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

UpgradeKind Arena::chooseUpgrade()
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

void Arena::spawnUpgrade(UpgradeKind kind, NE::Vector2 position)
{
    const float x = std::clamp(position.x, InteriorLeft + 24, InteriorRight - 24);
    const NE::Vector2 velocity{(randomUnit() - 0.5F) * 70.0F, 30};
    auto upgrade = std::make_unique<UpgradeObject>(kind, assets.upgrades[upgradeVisualIndex(kind)], velocity);
    upgrade->setPose(NE::Vector2{x, position.y + 4});
    scene.add(std::move(upgrade));
    sounds.push_back(SoundId::Drop);
}

void Arena::collectUpgrade(UpgradeKind kind, NE::Vector2 position)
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
        if (remainingLives < MaximumLives) {
            ++remainingLives;
        } else {
            totalScore += 500;
        }
        break;
    case UpgradeKind::Count:
        break;
    }
}

void Arena::processContacts()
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

void Arena::removeMissedUpgrades()
{
    for (NE::GameObject* object : scene.findByGroup("upgrade")) {
        if (object->transform().position.y > FieldBottom + 34) {
            scene.destroy(object->id());
        }
    }
}

void Arena::damageBlock(BlockObject& block, bool direct)
{
    const BlockKind kind = block.kind();
    const NE::Vector2 position = block.transform().position;
    const NE::Color color = assets.blocks[blockVisualIndex(kind)].glow;
    block.hit();
    int points = blockScore(kind);
    if (direct) {
        hitCombo = std::min(hitCombo + 1, 9);
        points *= hitCombo;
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

void Arena::resolveExplosions()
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

void Arena::loseLife()
{
    if (result != LevelOutcome::Playing) {
        return;
    }
    if (clearTimer >= 0) {
        return;
    }
    hitCombo = 0;
    clearTimedEffects();
    sounds.push_back(SoundId::BallLost);
    trauma = std::min(1.0F, trauma + 0.55F);

    for (NE::GameObject* object : scene.findByGroup("upgrade")) {
        scene.destroy(object->id());
    }

    --remainingLives;
    if (remainingLives <= 0) {
        remainingLives = 0;
        result = LevelOutcome::Lost;
        return;
    }
    if (paddle != nullptr) {
        paddle->setLaser(false);
    }
    respawnBall();
}

void Arena::finalizeClear()
{
    if (result != LevelOutcome::Playing) {
        return;
    }
    completionBonus = 1000 + remainingLives * 250;
    totalScore += completionBonus;
    clearTimer = -1;
    result = LevelOutcome::Cleared;
    clearTimedEffects();
    if (paddle != nullptr) {
        paddle->setLaser(false);
    }
}

void Arena::update(float deltaTime)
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

namespace
{
using Theme::Ink;
using Theme::Paper;
using Theme::Teal;

void drawFieldFrame(NE::Renderer2D& renderer)
{
    NE::DrawOptions shade;
    shade.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.08F};
    shade.layer = 1;
    shade.order = -20;
    renderer.drawRectangle(NE::Rect{FieldLeft - 5, FieldTop - 5, FieldRight - FieldLeft + 10, 10}, shade);
    renderer.drawRectangle(NE::Rect{FieldLeft - 5, FieldBottom - 5, FieldRight - FieldLeft + 10, 10}, shade);
    renderer.drawRectangle(NE::Rect{FieldLeft - 5, FieldTop - 5, 10, FieldBottom - FieldTop + 10}, shade);
    renderer.drawRectangle(NE::Rect{FieldRight - 5, FieldTop - 5, 10, FieldBottom - FieldTop + 10}, shade);

    NE::DrawOptions edge;
    edge.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.88F};
    edge.layer = 1;
    edge.order = -15;
    constexpr float Border = 2;
    renderer.drawRectangle(NE::Rect{FieldLeft, FieldTop, FieldRight - FieldLeft, Border}, edge);
    renderer.drawRectangle(NE::Rect{FieldLeft, FieldBottom - Border, FieldRight - FieldLeft, Border}, edge);
    renderer.drawRectangle(NE::Rect{FieldLeft, FieldTop, Border, FieldBottom - FieldTop}, edge);
    renderer.drawRectangle(NE::Rect{FieldRight - Border, FieldTop, Border, FieldBottom - FieldTop}, edge);

    NE::DrawOptions inner;
    inner.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.20F};
    inner.layer = 1;
    inner.order = -16;
    renderer.drawRectangle(NE::Rect{FieldLeft + 8, FieldTop + 8, FieldRight - FieldLeft - 16, 1}, inner);
    renderer.drawRectangle(NE::Rect{FieldLeft + 8, FieldBottom - 9, FieldRight - FieldLeft - 16, 1}, inner);
    renderer.drawRectangle(NE::Rect{FieldLeft + 8, FieldTop + 9, 1, FieldBottom - FieldTop - 18}, inner);
    renderer.drawRectangle(NE::Rect{FieldRight - 9, FieldTop + 9, 1, FieldBottom - FieldTop - 18}, inner);

    NE::DrawOptions corner;
    corner.color = Vermilion;
    corner.layer = 1;
    corner.order = -10;
    constexpr float Length = 24;
    constexpr float Thickness = 3;
    renderer.drawRectangle(NE::Rect{FieldLeft - 4, FieldTop - 4, Length, Thickness}, corner);
    renderer.drawRectangle(NE::Rect{FieldLeft - 4, FieldTop - 4, Thickness, Length}, corner);
    renderer.drawRectangle(NE::Rect{FieldRight - Length + 4, FieldTop - 4, Length, Thickness}, corner);
    renderer.drawRectangle(NE::Rect{FieldRight - Thickness + 4, FieldTop - 4, Thickness, Length}, corner);
    renderer.drawRectangle(NE::Rect{FieldLeft - 4, FieldBottom - Thickness + 4, Length, Thickness}, corner);
    renderer.drawRectangle(NE::Rect{FieldLeft - 4, FieldBottom - Length + 4, Thickness, Length}, corner);
    renderer.drawRectangle(NE::Rect{FieldRight - Length + 4, FieldBottom - Thickness + 4, Length, Thickness},
        corner);
    renderer.drawRectangle(NE::Rect{FieldRight - Thickness + 4, FieldBottom - Length + 4, Thickness, Length},
        corner);
}

void drawBalls(NE::Renderer2D& renderer, const std::vector<Ball>& balls)
{
    for (const Ball& ball : balls) {
        const NE::Vector2 center = ball.position;
        const float speed = NE::length(ball.velocity);
        if (!ball.attached && speed > 1) {
            const NE::Vector2 direction = ball.velocity / speed;
            for (int ghost = 1; ghost <= 4; ++ghost) {
                NE::DrawOptions options;
                options.color = NE::Color{Vermilion.red, Vermilion.green, Vermilion.blue,
                    0.14F / static_cast<float>(ghost)};
                options.layer = 6;
                options.order = -4 + static_cast<float>(ghost);
                renderer.drawCircle(NE::Circle{center - direction * (static_cast<float>(ghost) * 11),
                    BallRadius * (1.0F - 0.10F * static_cast<float>(ghost))}, options, NE::ShapeFill::Filled, 20);
            }
        }
        NE::DrawOptions glow;
        glow.color = NE::Color{Vermilion.red, Vermilion.green, Vermilion.blue, 0.10F};
        glow.layer = 6;
        glow.order = 0;
        renderer.drawCircle(NE::Circle{center, BallRadius * 2.8F}, glow, NE::ShapeFill::Filled, 24);
        glow.color = NE::Color{Vermilion.red, Vermilion.green, Vermilion.blue, 0.15F};
        renderer.drawCircle(NE::Circle{center, BallRadius * 1.65F}, glow, NE::ShapeFill::Filled, 24);

        NE::DrawOptions core;
        core.color = Paper;
        core.layer = 7;
        core.order = 0;
        renderer.drawCircle(NE::Circle{center, BallRadius}, core, NE::ShapeFill::Filled, 24);
        core.color = Ink;
        core.layer = 7;
        core.order = 1;
        core.lineWidth = 2.0F;
        renderer.drawCircle(NE::Circle{center, BallRadius + 0.5F}, core, NE::ShapeFill::Outline, 24);
        core.color = NE::Color{1.0F, 1.0F, 1.0F, 0.95F};
        core.layer = 7;
        core.order = 2;
        core.lineWidth = 1.0F;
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
            dot.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.42F - static_cast<float>(index) * 0.09F};
            dot.layer = 6;
            dot.order = 5;
            renderer.drawCircle(NE::Circle{source + NE::Vector2{0, -distance}, 2.6F}, dot,
                NE::ShapeFill::Filled, 14);
        }
    }
}

void drawBullets(NE::Renderer2D& renderer, const std::vector<Bullet>& bullets)
{
    for (const Bullet& bullet : bullets) {
        NE::DrawOptions glow;
        glow.color = NE::Color{Plum.red, Plum.green, Plum.blue, 0.22F};
        glow.layer = 6;
        glow.order = 0;
        renderer.drawCircle(NE::Circle{bullet.position, 7}, glow, NE::ShapeFill::Filled, 16);
        NE::DrawOptions line;
        line.color = Plum;
        line.layer = 6;
        line.order = 1;
        line.lineWidth = 2;
        renderer.drawLine(bullet.position, bullet.position + NE::Vector2{0, -18}, line);
        line.color = Paper;
        renderer.drawCircle(NE::Circle{bullet.position, 2.6F}, line, NE::ShapeFill::Filled, 12);
    }
}

void drawShield(NE::Renderer2D& renderer, float elapsed)
{
    const float pulse = 0.62F + 0.24F * std::sin(elapsed * 6.0F);
    const float left = InteriorLeft + 8;
    const float right = InteriorRight - 8;
    NE::DrawOptions glow;
    glow.color = NE::Color{Teal.red, Teal.green, Teal.blue, 0.07F + 0.05F * pulse};
    glow.layer = 3;
    glow.order = 0;
    renderer.drawRectangle(NE::Rect{left, InteriorBottom - 10, right - left, 15}, glow);
    NE::DrawOptions line;
    line.color = NE::Color{0.09F, 0.43F, 0.40F, 0.50F + 0.30F * pulse};
    line.layer = 3;
    line.order = 1;
    renderer.drawRectangle(NE::Rect{left, InteriorBottom - 4, right - left, 2}, line);
    for (float x = left + 4; x < right; x += 54) {
        line.color = NE::Color{0.36F, 0.72F, 0.58F, 0.38F};
        renderer.drawRectangle(NE::Rect{x, InteriorBottom - 7, 2, 5}, line);
    }
}
}

void Arena::draw(NE::Renderer2D& renderer) const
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

void Arena::setPointerTarget(float worldX, bool active)
{
    if (paddle != nullptr) {
        paddle->setPointerTarget(worldX, active);
    }
}

void Arena::setKeyboardAxis(float axis)
{
    if (paddle != nullptr) {
        paddle->setKeyboardAxis(axis);
    }
}

void Arena::requestLaunch()
{
    launchRequested = true;
}

LevelOutcome Arena::outcome() const
{
    return result;
}

const LevelData& Arena::level() const
{
    return currentLevel;
}

int Arena::score() const
{
    return totalScore;
}

int Arena::levelScore() const
{
    return totalScore - levelStartScore;
}

int Arena::clearBonus() const
{
    return completionBonus;
}

int Arena::lives() const
{
    return remainingLives;
}

int Arena::combo() const
{
    return hitCombo;
}

int Arena::blocksTotal() const
{
    return totalBlocks;
}

int Arena::blocksRemaining() const
{
    return remainingBlocks;
}

float Arena::effectRemaining(UpgradeKind kind) const
{
    switch (kind) {
    case UpgradeKind::Wide:
        return wideTimer;
    case UpgradeKind::Laser:
        return laserTimer;
    case UpgradeKind::Slow:
        return slowTimer;
    case UpgradeKind::Shield:
        return shieldTimer;
    case UpgradeKind::Multiball:
    case UpgradeKind::Life:
    case UpgradeKind::Count:
        return 0;
    }
    return 0;
}

bool Arena::waitingForLaunch() const
{
    for (const Ball& ball : balls) {
        if (ball.attached) {
            return true;
        }
    }
    return false;
}

float Arena::shakeTrauma() const
{
    return trauma;
}

std::vector<SoundId> Arena::takeSounds()
{
    return std::exchange(sounds, {});
}
}
