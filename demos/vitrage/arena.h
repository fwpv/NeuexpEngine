#pragma once

#include "arena_objects.h"
#include "assets.h"
#include "audio.h"
#include "effects.h"
#include "level.h"
#include "scene/scene.h"
#include "upgrade.h"

#include <cstdint>
#include <deque>
#include <random>
#include <vector>

namespace NeuexpEngine
{
class Renderer2D;
}

namespace Vitrage
{
constexpr int StartingLives = 3;
constexpr int MaximumLives = 5;

enum class LevelOutcome
{
    Playing,
    Cleared,
    Lost
};

// Игровая симуляция уровня: сцена с блоками, платформой и падающими
// улучшениями, физика улучшений, ручное управление шаром и эффекты.
class Arena
{
public:
    explicit Arena(const Assets& assets);
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;

    // Сбрасывает сцену, строит раскладку и запускает шар на платформе.
    void startLevel(const LevelData& level, int lives, int score, std::uint32_t seed);
    // Шаг симуляции; приложение вызывает его с фиксированным dT.
    void update(float deltaTime);
    void setPointerTarget(float worldX, bool active);
    void setKeyboardAxis(float axis);
    void requestLaunch();
    void setTextureFilter(NeuexpEngine::TextureFilter filter);

    // Мир уже переключён на камеру поля.
    void draw(NeuexpEngine::Renderer2D& renderer) const;

    LevelOutcome outcome() const;
    const LevelData& level() const;
    int score() const;
    // Очки, набранные на текущем уровне, включая бонус за прохождение.
    int levelScore() const;
    int clearBonus() const;
    int lives() const;
    int combo() const;
    int blocksTotal() const;
    int blocksRemaining() const;
    float effectRemaining(UpgradeKind kind) const;
    bool waitingForLaunch() const;
    // Сила тряски 0..1; приложение решает, применять ли её по настройке.
    float shakeTrauma() const;

    // Звуковые запросы, накопленные с прошлого вызова.
    std::vector<SoundId> takeSounds();

private:
    using BlockSnapshot = std::vector<NeuexpEngine::GameObject*>;

    void updateTimers(float deltaTime);
    bool bouncePaddle(Ball& ball);
    void bounceBlocks(Ball& ball, const BlockSnapshot& blocks);
    void bounceWalls(Ball& ball);
    void updateBalls(float deltaTime, const BlockSnapshot& blocks);
    void updateBullets(float deltaTime, const BlockSnapshot& blocks);
    void processContacts();
    void removeMissedUpgrades();
    void collectUpgrade(UpgradeKind kind, NeuexpEngine::Vector2 position);
    void spawnUpgrade(UpgradeKind kind, NeuexpEngine::Vector2 position);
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
    NeuexpEngine::Vector2 attachedBallPosition() const;
    float paddleCenterX() const;
    float paddleWidthValue() const;
    void clearTimedEffects();

    const Assets& assets;
    NeuexpEngine::Scene scene;
    PaddleObject* paddle = nullptr;
    std::vector<Ball> balls;
    std::vector<Bullet> bullets;
    Effects effects;
    std::vector<SoundId> sounds;
    std::deque<NeuexpEngine::Vector2> pendingExplosions;

    LevelData currentLevel;
    LevelOutcome result = LevelOutcome::Playing;
    int levelStartScore = 0;
    int totalScore = 0;
    int completionBonus = 0;
    int remainingLives = StartingLives;
    int totalBlocks = 0;
    int remainingBlocks = 0;
    int hitCombo = 0;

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
}
