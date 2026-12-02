#pragma once

#include "scene/scene.h"

namespace ScriptsDemo
{
struct State
{
    int score = 0;
    int health = 3;
    int collected = 0;
    int totalPickups = 0;
    float hitFlash = 0;
    bool exitUnlocked = false;
    bool completed = false;
    bool failed = false;
};

enum class Outcome
{
    Playing,
    Won,
    Lost
};

// Демонстрационный мир: объекты со скриптами и сценарный квестовый директор.
class World
{
public:
    World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    // Пересобирает арену; сценарный скрипт переживает clear() и сбрасывает состояние.
    void reset();
    void update(float deltaTime);

    NeuexpEngine::Scene& scene() { return arena; }
    const NeuexpEngine::Scene& scene() const { return arena; }
    const State& state() const { return status; }
    Outcome outcome() const { return result; }

private:
    void build();

    NeuexpEngine::Scene arena;
    State status;
    Outcome result = Outcome::Playing;
};
}
