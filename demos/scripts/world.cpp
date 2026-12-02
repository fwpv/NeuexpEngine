#include "world.h"

#include "app/input.h"
#include "collision/collider.h"
#include "core/math2d.h"
#include "physics/body.h"
#include "scene/object.h"
#include "scene/script.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <utility>

namespace
{
using namespace NeuexpEngine;

const Vector2 PlayerStart{120, 300};
constexpr float PlayerRadius = 14;
constexpr float PlayerSpeed = 165;
constexpr float DashSpeed = 380;
constexpr float DashDuration = 0.14F;
constexpr float DashCooldown = 0.8F;

class PlayerScript final : public Script
{
public:
    void onStart(ScriptContext& context) override
    {
        if (GameObject* owner = context.owner()) {
            owner->body().wake();
        }
    }

    void onInput(ScriptContext&, const Event& event) override
    {
        if (event.type == EventType::KeyPressed && !event.repeat) {
            if (event.key == Key::A || event.key == Key::ArrowLeft) {
                left = true;
            } else if (event.key == Key::D || event.key == Key::ArrowRight) {
                right = true;
            } else if (event.key == Key::W || event.key == Key::ArrowUp) {
                up = true;
            } else if (event.key == Key::S || event.key == Key::ArrowDown) {
                down = true;
            } else if (event.key == Key::Space) {
                dashRequested = true;
            }
        } else if (event.type == EventType::KeyReleased) {
            if (event.key == Key::A || event.key == Key::ArrowLeft) {
                left = false;
            } else if (event.key == Key::D || event.key == Key::ArrowRight) {
                right = false;
            } else if (event.key == Key::W || event.key == Key::ArrowUp) {
                up = false;
            } else if (event.key == Key::S || event.key == Key::ArrowDown) {
                down = false;
            }
        }
    }

    void onUpdate(ScriptContext& context, float deltaTime) override
    {
        GameObject* owner = context.owner();
        if (!owner) {
            return;
        }
        Vector2 direction{
            (right ? 1.0F : 0.0F) - (left ? 1.0F : 0.0F),
            (down ? 1.0F : 0.0F) - (up ? 1.0F : 0.0F)};
        if (lengthSquared(direction) > 0) {
            direction = normalized(direction);
            lastDirection = direction;
        }

        dashCooldown = std::max(0.0F, dashCooldown - deltaTime);
        if (dashRequested) {
            dashRequested = false;
            if (dashCooldown <= 0) {
                dashTime = DashDuration;
                dashCooldown = DashCooldown;
                dashDirection = lastDirection;
            }
        }

        if (dashTime > 0) {
            owner->body().velocity = dashDirection * DashSpeed;
            dashTime = std::max(0.0F, dashTime - deltaTime);
        } else {
            owner->body().velocity = direction * PlayerSpeed;
        }
        owner->body().wake();
    }

private:
    bool left = false;
    bool right = false;
    bool up = false;
    bool down = false;
    bool dashRequested = false;
    float dashTime = 0;
    float dashCooldown = 0;
    Vector2 lastDirection{1, 0};
    Vector2 dashDirection{1, 0};
};

class PickupScript final : public Script
{
public:
    PickupScript(ScriptsDemo::State& status, int points)
        : state(status)
        , value(points)
    {
    }

    void onContact(ScriptContext& context, const PhysicsContactEvent& event) override
    {
        if (event.phase != ContactPhase::Begin) {
            return;
        }
        const ObjectId self = context.ownerId();
        const ObjectId otherId = event.contact.first == self ? event.contact.second : event.contact.first;
        const GameObject* other = context.scene().find(otherId);
        if (!other || other->group() != "player") {
            return;
        }
        state.score += value;
        context.scene().destroy(self);
    }

private:
    ScriptsDemo::State& state;
    int value = 0;
};

class HazardScript final : public Script
{
public:
    explicit HazardScript(ScriptsDemo::State& status)
        : state(status)
    {
    }

    void onContact(ScriptContext& context, const PhysicsContactEvent& event) override
    {
        if (event.phase == ContactPhase::End) {
            return;
        }
        const ObjectId self = context.ownerId();
        const ObjectId otherId = event.contact.first == self ? event.contact.second : event.contact.first;
        const GameObject* other = context.scene().find(otherId);
        if (!other || other->group() != "player" || cooldown > 0) {
            return;
        }
        cooldown = 1.0F;
        state.hitFlash = 0.25F;
        --state.health;
        if (state.health <= 0) {
            state.failed = true;
        }
    }

    void onUpdate(ScriptContext&, float deltaTime) override
    {
        cooldown = std::max(0.0F, cooldown - deltaTime);
        state.hitFlash = std::max(0.0F, state.hitFlash - deltaTime);
    }

private:
    ScriptsDemo::State& state;
    float cooldown = 0;
};

class ExitScript final : public Script
{
public:
    explicit ExitScript(ScriptsDemo::State& status)
        : state(status)
    {
    }

    void onContact(ScriptContext& context, const PhysicsContactEvent& event) override
    {
        if (event.phase == ContactPhase::End) {
            return;
        }
        const ObjectId self = context.ownerId();
        const ObjectId otherId = event.contact.first == self ? event.contact.second : event.contact.first;
        const GameObject* other = context.scene().find(otherId);
        if (other && other->group() == "player" && state.exitUnlocked) {
            state.completed = true;
        }
    }

private:
    ScriptsDemo::State& state;
};

// Сценарный директор: следит за предметами через события сцены, а не через
// специальные ветки в физике или рендерере.
class QuestScript final : public Script
{
public:
    explicit QuestScript(ScriptsDemo::State& status)
        : state(status)
    {
    }

    void onStart(ScriptContext& context) override
    {
        pickups.clear();
        for (const GameObject* object : context.scene().findByGroup("pickup")) {
            pickups.insert(object->id());
        }
        state.totalPickups = static_cast<int>(pickups.size());
        state.collected = 0;
        state.exitUnlocked = false;
    }

    void onSceneEvent(ScriptContext& context, const SceneEvent& event) override
    {
        if (event.type == SceneEventType::Cleared) {
            pickups.clear();
            state.totalPickups = 0;
            state.collected = 0;
            state.exitUnlocked = false;
            return;
        }
        if (event.type == SceneEventType::ObjectAdded) {
            const GameObject* object = context.scene().find(event.object);
            if (object && object->group() == "pickup") {
                pickups.insert(event.object);
                state.totalPickups = static_cast<int>(pickups.size());
            }
            return;
        }
        if (event.type == SceneEventType::ObjectRemoved && pickups.erase(event.object) > 0) {
            state.collected = state.totalPickups - static_cast<int>(pickups.size());
            if (pickups.empty() && state.totalPickups > 0) {
                state.exitUnlocked = true;
            }
        }
    }

private:
    ScriptsDemo::State& state;
    std::set<ObjectId> pickups;
};

// Обычный подкласс GameObject: показывает, что скрипты — лишь один из способов.
class Patrol final : public GameObject
{
public:
    Patrol(float left, float right, float speed)
        : minX(left)
        , maxX(right)
        , patrolSpeed(speed)
    {
    }

    void update(float deltaTime) override
    {
        Transform2& pose = transform();
        pose.position.x += direction * patrolSpeed * deltaTime;
        if (pose.position.x < minX) {
            pose.position.x = minX;
            direction = 1;
        } else if (pose.position.x > maxX) {
            pose.position.x = maxX;
            direction = -1;
        }
        pose.rotation += deltaTime * direction * 0.8F;
    }

private:
    float minX;
    float maxX;
    float patrolSpeed;
    float direction = 1;
};

void addWall(Scene& scene, Rect area)
{
    auto wall = std::make_unique<GameObject>();
    wall->setGroup("wall");
    wall->collider() = Collider{Rect{area.position, area.size}};
    scene.add(std::move(wall));
}

ObjectId addCircleSensor(Scene& scene, const char* group, Vector2 position, float radius,
    std::unique_ptr<Script> script = nullptr)
{
    auto object = std::make_unique<GameObject>();
    object->setGroup(group);
    object->collider() = Collider{Circle{Vector2{0, 0}, radius}};
    object->collider().trigger = true;
    object->transform().position = position;
    if (script) {
        object->attachScript(std::move(script));
    }
    return scene.add(std::move(object));
}

ObjectId addRectSensor(Scene& scene, const char* group, Rect area,
    std::unique_ptr<Script> script = nullptr)
{
    auto object = std::make_unique<GameObject>();
    object->setGroup(group);
    object->collider() = Collider{Rect{Vector2{0, 0}, area.size}};
    object->collider().trigger = true;
    object->transform().position = area.position;
    if (script) {
        object->attachScript(std::move(script));
    }
    return scene.add(std::move(object));
}
}

namespace ScriptsDemo
{
World::World()
{
    arena.camera().referenceSize = Size2{800, 600};
    arena.camera().position = Vector2{400, 300};
    arena.camera().mode = ViewportMode::Fit;
    arena.physics().gravity = Vector2{0, 0};
    arena.attachScript(std::make_unique<QuestScript>(status));

    resultScene.camera().referenceSize = Size2{800, 600};
    resultScene.camera().position = Vector2{400, 300};
    resultScene.camera().mode = ViewportMode::Fit;
    reset();
}

void World::reset()
{
    status = State{};
    result = Outcome::Playing;
    active = &arena;
    resultScene.clear();
    arena.clear();
    build();
}

void World::update(float deltaTime)
{
    if (active == &resultScene) {
        return;
    }
    arena.update(deltaTime);
    if (status.completed) {
        result = Outcome::Won;
        active = &resultScene;
    } else if (status.failed) {
        result = Outcome::Lost;
        active = &resultScene;
    }
}

void World::build()
{
    addWall(arena, Rect{0, 0, 800, 20});
    addWall(arena, Rect{0, 580, 800, 20});
    addWall(arena, Rect{0, 20, 20, 560});
    addWall(arena, Rect{780, 20, 20, 560});

    addRectSensor(arena, "exit", Rect{730, 250, 40, 100},
        std::make_unique<ExitScript>(status));

    addCircleSensor(arena, "pickup", Vector2{260, 140}, 12,
        std::make_unique<PickupScript>(status, 10));
    addCircleSensor(arena, "pickup", Vector2{400, 450}, 12,
        std::make_unique<PickupScript>(status, 10));
    addCircleSensor(arena, "pickup", Vector2{570, 150}, 12,
        std::make_unique<PickupScript>(status, 10));

    addCircleSensor(arena, "hazard", Vector2{600, 300}, 28,
        std::make_unique<HazardScript>(status));

    auto player = std::make_unique<GameObject>();
    player->setName("player");
    player->setGroup("player");
    player->collider() = Collider{Circle{Vector2{0, 0}, PlayerRadius}};
    player->transform().position = PlayerStart;
    PhysicsBody body;
    body.type = BodyType::Dynamic;
    body.gravityScale = 0;
    body.linearDamping = 0;
    player->enablePhysics(body);
    player->attachScript(std::make_unique<PlayerScript>());
    arena.add(std::move(player));

    auto patrol = std::make_unique<Patrol>(300, 500, 70);
    patrol->setGroup("legacy");
    patrol->collider() = Collider{Circle{Vector2{0, 0}, 16}};
    patrol->collider().trigger = true;
    patrol->transform().position = Vector2{320, 80};
    arena.add(std::move(patrol));

    status.totalPickups = static_cast<int>(arena.findByGroup("pickup").size());
    status.collected = 0;
}
}
