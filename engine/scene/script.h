#pragma once

#include "object_id.h"

namespace NeuexpEngine
{
class GameObject;
class Scene;
class InputState;
struct Event;
struct PhysicsContactEvent;

// События состава сцены, которые получают запущенные скрипты.
enum class SceneEventType
{
    ObjectAdded,
    ObjectRemoved,
    Cleared
};

struct SceneEvent
{
    SceneEventType type = SceneEventType::Cleared;
    ObjectId object = 0;
};

// Контекст одного вызова скрипта. Действителен только во время вызова;
// сцена и владелец при этом остаются живы.
class ScriptContext
{
public:
    Scene& scene() const { return *ownerScene; }
    // nullptr у сценарного скрипта, прикреплённого к самой сцене.
    GameObject* owner() const { return ownerObject; }
    ObjectId ownerId() const;

private:
    friend class Scene;
    ScriptContext(Scene& scene, GameObject* owner);

    Scene* ownerScene = nullptr;
    GameObject* ownerObject = nullptr;
};

// Поведение объекта или сцены. Хуки вызывает сцена: onStart — один раз перед
// первым обновлением, onUpdate — на каждом шаге сцены, onStop — перед разрушением.
// Наследник переопределяет только нужные хуки.
class Script
{
public:
    Script() = default;
    virtual ~Script() = default;
    Script(const Script&) = delete;
    Script& operator=(const Script&) = delete;
    Script(Script&&) = delete;
    Script& operator=(Script&&) = delete;

    virtual void onStart(ScriptContext&) {}
    virtual void onUpdate(ScriptContext&, float) {}
    virtual void onStop(ScriptContext&) {}
    virtual void onInput(ScriptContext&, const Event&) {}
    virtual void onContact(ScriptContext&, const PhysicsContactEvent&) {}
    virtual void onSceneEvent(ScriptContext&, const SceneEvent&) {}

private:
    friend class Scene;
    bool started = false;
};
}
