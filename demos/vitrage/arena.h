#pragma once

#include "resources.h"
#include "level.h"
#include "types.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace NeuexpEngine
{
class Renderer2D;
}

namespace Vitrage
{
// Игровая симуляция уровня: сцена с блоками, платформой и падающими
// улучшениями, физика улучшений, ручное управление шаром и эффекты.
class Arena
{
public:
    explicit Arena(const Assets& assets);
    ~Arena();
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
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
