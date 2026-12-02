#include "scene.h"
#include "app/input.h"
#include "graphics/renderer.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace
{
// Обход объектов нельзя прерывать освобождением памяти, поэтому clear() внутри update()
// только помечает объекты удалёнными.
class UpdateGuard
{
public:
    explicit UpdateGuard(bool& value)
        : flag(value)
    {
        flag = true;
    }

    ~UpdateGuard()
    {
        flag = false;
    }

    UpdateGuard(const UpdateGuard&) = delete;
    UpdateGuard& operator=(const UpdateGuard&) = delete;

private:
    bool& flag;
};
}

namespace NeuexpEngine
{
Scene::~Scene()
{
    const std::size_t count = objects.size();
    for (std::size_t index = 0; index < count; ++index) {
        stopObjectScripts(*objects[index]);
    }
    stopSceneScripts();
    objects.clear();
    physicsWorld.clear();
}

ObjectId Scene::add(std::unique_ptr<GameObject> object)
{
    if (!object) {
        throw std::invalid_argument("Scene::add needs an object.");
    }
    object->objectId = nextObjectId;
    ++nextObjectId;
    objects.push_back(std::move(object));
    const ObjectId id = objects.back()->objectId;
    dispatchSceneEvent(SceneEvent{SceneEventType::ObjectAdded, id});
    return id;
}

Script& Scene::attachScript(std::unique_ptr<Script> script)
{
    if (!script) {
        throw std::invalid_argument("Scene::attachScript needs a script.");
    }
    sceneScripts.push_back(std::move(script));
    return *sceneScripts.back();
}

void Scene::handleInput(const InputState& input)
{
    startPendingScripts();
    for (const Event& event : input.events()) {
        dispatchInput(event);
    }
}

void Scene::destroy(ObjectId id)
{
    for (const auto& object : objects) {
        if (!object->removalPending && object->objectId == id) {
            object->removalPending = true;
            return;
        }
    }
}

GameObject* Scene::find(ObjectId id)
{
    for (const auto& object : objects) {
        if (!object->removalPending && object->objectId == id) {
            return object.get();
        }
    }
    return nullptr;
}

const GameObject* Scene::find(ObjectId id) const
{
    for (const auto& object : objects) {
        if (!object->removalPending && object->objectId == id) {
            return object.get();
        }
    }
    return nullptr;
}

GameObject* Scene::findByName(std::string_view name)
{
    for (const auto& object : objects) {
        if (!object->removalPending && object->objectName == name) {
            return object.get();
        }
    }
    return nullptr;
}

const GameObject* Scene::findByName(std::string_view name) const
{
    for (const auto& object : objects) {
        if (!object->removalPending && object->objectName == name) {
            return object.get();
        }
    }
    return nullptr;
}

std::vector<GameObject*> Scene::findByGroup(std::string_view group)
{
    std::vector<GameObject*> result;
    for (const auto& object : objects) {
        if (!object->removalPending && object->objectGroup == group) {
            result.push_back(object.get());
        }
    }
    return result;
}

std::vector<const GameObject*> Scene::findByGroup(std::string_view group) const
{
    std::vector<const GameObject*> result;
    for (const auto& object : objects) {
        if (!object->removalPending && object->objectGroup == group) {
            result.push_back(object.get());
        }
    }
    return result;
}

std::vector<GameObject*> Scene::findAll()
{
    std::vector<GameObject*> result;
    for (const auto& object : objects) {
        if (!object->removalPending) {
            result.push_back(object.get());
        }
    }
    return result;
}

std::vector<const GameObject*> Scene::findAll() const
{
    std::vector<const GameObject*> result;
    for (const auto& object : objects) {
        if (!object->removalPending) {
            result.push_back(object.get());
        }
    }
    return result;
}

std::size_t Scene::count() const
{
    const auto live = std::count_if(objects.begin(), objects.end(),
        [](const std::unique_ptr<GameObject>& object) { return !object->removalPending; });
    return static_cast<std::size_t>(live);
}

void Scene::update(float deltaTime)
{
    releaseRemoved();
    // Объекты, добавленные во время обновления, начинают обновляться следующим вызовом,
    // поэтому проход ограничен числом объектов на его начало.
    const std::size_t scheduled = objects.size();
    const UpdateGuard guard(updating);
    startPendingScripts();

    for (std::size_t index = 0; index < scheduled; ++index) {
        GameObject& object = *objects[index];
        if (object.removalPending) {
            continue;
        }
        object.update(deltaTime);
        if (!object.removalPending) {
            updateObjectScripts(object, deltaTime);
        }
    }
    updateSceneScripts(deltaTime);

    if (!clearPending) {
        std::vector<GameObject*> subjects;
        subjects.reserve(scheduled);
        for (std::size_t index = 0; index < scheduled; ++index) {
            if (!objects[index]->removalPending) {
                subjects.push_back(objects[index].get());
            }
        }
        if (deltaTime > 0) {
            // Физика идёт после обновления объектов: их изменения поз и скоростей входят
            // в текущий шаг, а записанные позы тел попадут в отрисовку этого же кадра.
            physicsWorld.step(subjects, deltaTime);
            // Копия нужна, потому что обработчик контакта может очистить сцену.
            const std::vector<PhysicsContactEvent> events = physicsWorld.contactEvents();
            for (const PhysicsContactEvent& event : events) {
                dispatchContact(event);
            }
        }
    }
    releaseRemoved();
}

void Scene::draw(Renderer2D& renderer) const
{
    for (const auto& object : objects) {
        if (!object->removalPending && object->visible) {
            object->draw(renderer);
        }
    }
}

bool Scene::createView(int width, int height, CameraView& result, CameraError& error) const
{
    return viewCamera.createView(Viewport{0, 0, width, height}, result, error);
}

void Scene::clear()
{
    for (const auto& object : objects) {
        object->removalPending = true;
    }
    clearPending = true;
    physicsWorld.clear();
    if (!updating) {
        releaseRemoved();
    }
}

void Scene::releaseRemoved()
{
    if (clearPending) {
        clearPending = false;
        std::vector<std::unique_ptr<GameObject>> removed;
        for (auto object = objects.begin(); object != objects.end();) {
            if ((*object)->removalPending) {
                removed.push_back(std::move(*object));
                object = objects.erase(object);
            } else {
                ++object;
            }
        }
        for (const auto& object : removed) {
            stopObjectScripts(*object);
        }
        dispatchSceneEvent(SceneEvent{SceneEventType::Cleared, 0});
        return;
    }

    std::vector<std::unique_ptr<GameObject>> removed;
    for (auto object = objects.begin(); object != objects.end();) {
        if ((*object)->removalPending) {
            removed.push_back(std::move(*object));
            object = objects.erase(object);
        } else {
            ++object;
        }
    }
    for (const auto& object : removed) {
        stopObjectScripts(*object);
        dispatchSceneEvent(SceneEvent{SceneEventType::ObjectRemoved, object->objectId});
    }
}

void Scene::startPendingScripts()
{
    const std::size_t objectCount = objects.size();
    for (std::size_t index = 0; index < objectCount; ++index) {
        GameObject& object = *objects[index];
        if (object.removalPending) {
            continue;
        }
        const std::size_t scriptCount = object.scripts.size();
        for (std::size_t scriptIndex = 0; scriptIndex < scriptCount; ++scriptIndex) {
            Script& script = *object.scripts[scriptIndex];
            if (script.started) {
                continue;
            }
            if (object.removalPending) {
                break;
            }
            ScriptContext context(*this, &object);
            script.started = true;
            script.onStart(context);
        }
    }

    const std::size_t sceneCount = sceneScripts.size();
    for (std::size_t index = 0; index < sceneCount; ++index) {
        Script& script = *sceneScripts[index];
        if (script.started) {
            continue;
        }
        ScriptContext context(*this, nullptr);
        script.started = true;
        script.onStart(context);
    }
}

void Scene::updateObjectScripts(GameObject& object, float deltaTime)
{
    const std::size_t scriptCount = object.scripts.size();
    for (std::size_t index = 0; index < scriptCount; ++index) {
        if (object.removalPending) {
            break;
        }
        Script& script = *object.scripts[index];
        if (!script.started) {
            continue;
        }
        ScriptContext context(*this, &object);
        script.onUpdate(context, deltaTime);
    }
}

void Scene::updateSceneScripts(float deltaTime)
{
    const std::size_t count = sceneScripts.size();
    for (std::size_t index = 0; index < count; ++index) {
        Script& script = *sceneScripts[index];
        if (!script.started) {
            continue;
        }
        ScriptContext context(*this, nullptr);
        script.onUpdate(context, deltaTime);
    }
}

void Scene::dispatchInput(const Event& event)
{
    const std::size_t objectCount = objects.size();
    for (std::size_t objectIndex = 0; objectIndex < objectCount; ++objectIndex) {
        GameObject& object = *objects[objectIndex];
        if (object.removalPending) {
            continue;
        }
        const std::size_t scriptCount = object.scripts.size();
        for (std::size_t scriptIndex = 0; scriptIndex < scriptCount; ++scriptIndex) {
            if (object.removalPending) {
                break;
            }
            Script& script = *object.scripts[scriptIndex];
            if (!script.started) {
                continue;
            }
            ScriptContext context(*this, &object);
            script.onInput(context, event);
        }
    }

    const std::size_t sceneCount = sceneScripts.size();
    for (std::size_t index = 0; index < sceneCount; ++index) {
        Script& script = *sceneScripts[index];
        if (!script.started) {
            continue;
        }
        ScriptContext context(*this, nullptr);
        script.onInput(context, event);
    }
}

void Scene::dispatchContact(const PhysicsContactEvent& event)
{
    const auto deliver = [this, &event](ObjectId id) {
        GameObject* object = find(id);
        if (!object) {
            return;
        }
        const std::size_t scriptCount = object->scripts.size();
        for (std::size_t index = 0; index < scriptCount; ++index) {
            if (object->removalPending) {
                break;
            }
            Script& script = *object->scripts[index];
            if (!script.started) {
                continue;
            }
            ScriptContext context(*this, object);
            script.onContact(context, event);
        }
    };

    deliver(event.contact.first);
    deliver(event.contact.second);

    const std::size_t count = sceneScripts.size();
    for (std::size_t index = 0; index < count; ++index) {
        Script& script = *sceneScripts[index];
        if (!script.started) {
            continue;
        }
        ScriptContext context(*this, nullptr);
        script.onContact(context, event);
    }
}

void Scene::dispatchSceneEvent(const SceneEvent& event)
{
    const std::size_t objectCount = objects.size();
    for (std::size_t objectIndex = 0; objectIndex < objectCount; ++objectIndex) {
        GameObject& object = *objects[objectIndex];
        if (object.removalPending) {
            continue;
        }
        const std::size_t scriptCount = object.scripts.size();
        for (std::size_t scriptIndex = 0; scriptIndex < scriptCount; ++scriptIndex) {
            if (object.removalPending) {
                break;
            }
            Script& script = *object.scripts[scriptIndex];
            if (!script.started) {
                continue;
            }
            ScriptContext context(*this, &object);
            script.onSceneEvent(context, event);
        }
    }

    const std::size_t sceneCount = sceneScripts.size();
    for (std::size_t index = 0; index < sceneCount; ++index) {
        Script& script = *sceneScripts[index];
        if (!script.started) {
            continue;
        }
        ScriptContext context(*this, nullptr);
        script.onSceneEvent(context, event);
    }
}

void Scene::stopObjectScripts(GameObject& object)
{
    const std::size_t scriptCount = object.scripts.size();
    for (std::size_t index = 0; index < scriptCount; ++index) {
        Script& script = *object.scripts[index];
        if (!script.started) {
            continue;
        }
        ScriptContext context(*this, &object);
        script.onStop(context);
        script.started = false;
    }
}

void Scene::stopSceneScripts()
{
    const std::size_t count = sceneScripts.size();
    for (std::size_t index = 0; index < count; ++index) {
        Script& script = *sceneScripts[index];
        if (!script.started) {
            continue;
        }
        ScriptContext context(*this, nullptr);
        script.onStop(context);
        script.started = false;
    }
}
}
