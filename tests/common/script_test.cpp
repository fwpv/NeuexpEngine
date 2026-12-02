#include "app/input.h"
#include "collision/collider.h"
#include "physics/body.h"
#include "scene/object.h"
#include "scene/scene.h"
#include "scene/script.h"

#include <algorithm>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace
{
using namespace NeuexpEngine;

void require(bool condition, const std::string& message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

// Скрипт-наблюдатель: тесты задают только нужные хуки.
class ProbeScript final : public Script
{
public:
    std::function<void(ScriptContext&)> startHook;
    std::function<void(ScriptContext&, float)> updateHook;
    std::function<void(ScriptContext&)> stopHook;
    std::function<void(ScriptContext&, const Event&)> inputHook;
    std::function<void(ScriptContext&, const PhysicsContactEvent&)> contactHook;
    std::function<void(ScriptContext&, const SceneEvent&)> sceneEventHook;

    void onStart(ScriptContext& context) override
    {
        if (startHook) {
            startHook(context);
        }
    }

    void onUpdate(ScriptContext& context, float deltaTime) override
    {
        if (updateHook) {
            updateHook(context, deltaTime);
        }
    }

    void onStop(ScriptContext& context) override
    {
        if (stopHook) {
            stopHook(context);
        }
    }

    void onInput(ScriptContext& context, const Event& event) override
    {
        if (inputHook) {
            inputHook(context, event);
        }
    }

    void onContact(ScriptContext& context, const PhysicsContactEvent& event) override
    {
        if (contactHook) {
            contactHook(context, event);
        }
    }

    void onSceneEvent(ScriptContext& context, const SceneEvent& event) override
    {
        if (sceneEventHook) {
            sceneEventHook(context, event);
        }
    }
};

ProbeScript& attach(GameObject& object)
{
    auto script = std::make_unique<ProbeScript>();
    ProbeScript* result = script.get();
    object.attachScript(std::move(script));
    return *result;
}

ProbeScript& attach(Scene& scene)
{
    auto script = std::make_unique<ProbeScript>();
    ProbeScript* result = script.get();
    scene.attachScript(std::move(script));
    return *result;
}

class JournalObject final : public GameObject
{
public:
    JournalObject(std::vector<std::string>& target, std::string label)
        : journal(target)
        , name(std::move(label))
    {
    }

    void update(float) override
    {
        journal.push_back("object " + name);
    }

private:
    std::vector<std::string>& journal;
    std::string name;
};

void recordStart(ProbeScript& script, std::vector<std::string>& journal, const std::string& label)
{
    script.startHook = [&journal, label](ScriptContext& context) {
        journal.push_back("start " + label + " owner=" + std::to_string(context.ownerId()));
    };
}

void recordUpdate(ProbeScript& script, std::vector<std::string>& journal, const std::string& label)
{
    script.updateHook = [&journal, label](ScriptContext&, float deltaTime) {
        journal.push_back("update " + label + " dt=" + std::to_string(deltaTime));
    };
}

void recordStop(ProbeScript& script, std::vector<std::string>& journal, const std::string& label)
{
    script.stopHook = [&journal, label](ScriptContext&) {
        journal.push_back("stop " + label);
    };
}

void testLifecycleAndOrder()
{
    std::vector<std::string> journal;
    Scene scene;
    auto first = std::make_unique<JournalObject>(journal, "first");
    ProbeScript& firstA = attach(*first);
    recordStart(firstA, journal, "first-a");
    recordUpdate(firstA, journal, "first-a");
    recordStop(firstA, journal, "first-a");
    ProbeScript& firstB = attach(*first);
    recordStart(firstB, journal, "first-b");
    recordUpdate(firstB, journal, "first-b");
    recordStop(firstB, journal, "first-b");
    const ObjectId firstId = scene.add(std::move(first));

    auto second = std::make_unique<JournalObject>(journal, "second");
    ProbeScript& secondA = attach(*second);
    recordStart(secondA, journal, "second-a");
    recordUpdate(secondA, journal, "second-a");
    recordStop(secondA, journal, "second-a");
    const ObjectId secondId = scene.add(std::move(second));

    ProbeScript& sceneScript = attach(scene);
    recordStart(sceneScript, journal, "scene");
    recordUpdate(sceneScript, journal, "scene");
    recordStop(sceneScript, journal, "scene");
    sceneScript.sceneEventHook = [&journal](ScriptContext&, const SceneEvent& event) {
        if (event.type == SceneEventType::ObjectRemoved) {
            journal.push_back("removed " + std::to_string(event.object));
        }
    };

    scene.update(0.25F);
    const std::vector<std::string> expectedStart{
        "start first-a owner=" + std::to_string(firstId),
        "start first-b owner=" + std::to_string(firstId),
        "start second-a owner=" + std::to_string(secondId),
        "start scene owner=0",
        "object first",
        "update first-a dt=0.250000",
        "update first-b dt=0.250000",
        "object second",
        "update second-a dt=0.250000",
        "update scene dt=0.250000"};
    require(journal == expectedStart, "Script start/update order is wrong.");

    journal.clear();
    scene.destroy(firstId);
    scene.update(0.5F);
    const std::vector<std::string> expectedRemoval{
        "stop first-a",
        "stop first-b",
        "removed " + std::to_string(firstId),
        "object second",
        "update second-a dt=0.500000",
        "update scene dt=0.500000"};
    require(journal == expectedRemoval, "Script stop or removal event order is wrong.");

    journal.clear();
    scene.clear();
    require(scene.count() == 0, "Clear must remove all objects.");
    require(journal == std::vector<std::string>{"stop second-a"},
        "Clearing must stop object scripts.");
    journal.clear();
    scene.update(0.0F);
    require(journal == std::vector<std::string>{"update scene dt=0.000000"},
        "Scene script must survive clear().");
    scene.attachScript(std::make_unique<ProbeScript>()); // не должен сломать сцену после clear()
}

void testInputOncePerFrame()
{
    Scene scene;
    auto object = std::make_unique<GameObject>();
    ProbeScript& script = attach(*object);
    int starts = 0;
    int inputs = 0;
    int updates = 0;
    script.startHook = [&starts](ScriptContext&) { ++starts; };
    script.inputHook = [&inputs](ScriptContext&, const Event& event) {
        require(event.type == EventType::KeyPressed, "Input event type changed.");
        ++inputs;
    };
    script.updateHook = [&updates](ScriptContext&, float) { ++updates; };
    scene.add(std::move(object));

    InputState input;
    input.beginFrame();
    Event event;
    event.type = EventType::KeyPressed;
    event.key = Key::Space;
    input.handleEvent(event);

    scene.handleInput(input);
    require(starts == 1 && inputs == 1, "Input must start scripts and be delivered once.");
    require(updates == 0, "Input must not update the simulation.");
    scene.update(0.1F);
    scene.update(0.1F);
    require(inputs == 1, "Input event was duplicated across fixed steps.");
    require(updates == 2, "Every scene update must update the script.");
}

void testContacts()
{
    Scene scene;
    std::vector<ContactPhase> firstPhases;
    std::vector<ContactPhase> secondPhases;
    std::vector<ContactPhase> scenePhases;
    int unrelatedContacts = 0;

    auto addSensor = [&scene](Vector2 position, ProbeScript** result) {
        auto object = std::make_unique<GameObject>();
        object->collider() = Collider{Circle{Vector2{0, 0}, 10}};
        object->collider().trigger = true;
        object->transform().position = position;
        PhysicsBody body;
        body.type = BodyType::Dynamic;
        body.gravityScale = 0;
        object->enablePhysics(body);
        ProbeScript& script = attach(*object);
        if (result) {
            *result = &script;
        }
        return scene.add(std::move(object));
    };

    ProbeScript* first = nullptr;
    ProbeScript* second = nullptr;
    const ObjectId firstId = addSensor(Vector2{0, 0}, &first);
    const ObjectId secondId = addSensor(Vector2{8, 0}, &second);
    first->contactHook = [&firstPhases](ScriptContext& context, const PhysicsContactEvent& event) {
        require(context.ownerId() != 0, "Object script must have an owner.");
        firstPhases.push_back(event.phase);
    };
    second->contactHook = [&secondPhases](ScriptContext&, const PhysicsContactEvent& event) {
        secondPhases.push_back(event.phase);
    };

    auto unrelated = std::make_unique<GameObject>();
    unrelated->collider() = Collider{Circle{Vector2{0, 0}, 10}};
    unrelated->transform().position = Vector2{500, 0};
    ProbeScript& unrelatedScript = attach(*unrelated);
    unrelatedScript.contactHook = [&unrelatedContacts](ScriptContext&, const PhysicsContactEvent&) {
        ++unrelatedContacts;
    };
    scene.add(std::move(unrelated));

    ProbeScript& sceneScript = attach(scene);
    sceneScript.contactHook = [&scenePhases](ScriptContext& context, const PhysicsContactEvent& event) {
        require(context.owner() == nullptr && context.ownerId() == 0, "Scene script must not have an owner.");
        scenePhases.push_back(event.phase);
    };

    scene.update(1.0F / 60.0F);
    require(firstPhases.size() == 1 && firstPhases[0] == ContactPhase::Begin, "First object must see Begin.");
    require(secondPhases.size() == 1 && secondPhases[0] == ContactPhase::Begin, "Second object must see Begin.");
    require(scenePhases.size() == 1 && scenePhases[0] == ContactPhase::Begin, "Scene script must see Begin.");
    require(unrelatedContacts == 0, "Unrelated object must not receive contacts.");

    scene.update(1.0F / 60.0F);
    require(firstPhases.size() == 2 && firstPhases[1] == ContactPhase::Persist, "Contact must persist.");
    require(scenePhases.size() == 2 && scenePhases[1] == ContactPhase::Persist, "Scene contact must persist.");

    GameObject* moved = scene.find(secondId);
    require(moved != nullptr, "Second sensor must exist.");
    moved->setPose(Vector2{100, 0});
    scene.update(1.0F / 60.0F);
    require(!firstPhases.empty() && firstPhases.back() == ContactPhase::End, "Contact must end.");
    require(!scenePhases.empty() && scenePhases.back() == ContactPhase::End, "Scene contact must end.");
    require(scene.find(firstId) != nullptr, "First sensor must stay in the scene.");
}

void testSceneEvents()
{
    std::vector<std::string> journal;
    Scene scene;
    ProbeScript& sceneScript = attach(scene);
    sceneScript.startHook = [&journal](ScriptContext& context) {
        journal.push_back("start owner=" + std::to_string(context.ownerId()));
    };
    sceneScript.sceneEventHook = [&journal](ScriptContext&, const SceneEvent& event) {
        const char* type = event.type == SceneEventType::ObjectAdded ? "added"
            : event.type == SceneEventType::ObjectRemoved ? "removed" : "cleared";
        journal.push_back(std::string(type) + " " + std::to_string(event.object));
    };
    scene.update(0.0F);
    require(journal == std::vector<std::string>{"start owner=0"}, "Scene script must start without objects.");

    auto object = std::make_unique<GameObject>();
    ProbeScript& objectScript = attach(*object);
    objectScript.stopHook = [&journal](ScriptContext&) { journal.push_back("stop object"); };
    const ObjectId objectId = scene.add(std::move(object));
    require(journal.back() == "added " + std::to_string(objectId), "ObjectAdded event is missing.");

    scene.update(0.0F);
    scene.destroy(objectId);
    scene.update(0.0F);
    require(journal.back() == "removed " + std::to_string(objectId), "ObjectRemoved event is missing.");
    require(std::count(journal.begin(), journal.end(), "stop object") == 1, "Object script must stop once.");

    scene.clear();
    require(journal.back() == "cleared 0", "Cleared event is missing.");
    require(scene.count() == 0, "Scene must be empty after clear.");

    auto later = std::make_unique<GameObject>();
    const ObjectId laterId = scene.add(std::move(later));
    require(journal.back() == "added " + std::to_string(laterId),
        "Scene script must survive clear and receive new objects.");
}

void testDeferredActions()
{
    Scene scene;
    std::vector<std::string> journal;
    auto object = std::make_unique<GameObject>();
    ProbeScript& script = attach(*object);
    const ObjectId id = scene.add(std::move(object));
    script.updateHook = [&journal, id](ScriptContext& context, float) {
        journal.push_back("update " + std::to_string(context.ownerId()));
        context.scene().destroy(id);
    };
    script.stopHook = [&journal](ScriptContext&) { journal.push_back("stop"); };

    scene.update(0.1F);
    require(journal == std::vector<std::string>{"update " + std::to_string(id), "stop"},
        "Owner destruction must be deferred to the end of the step.");
    journal.clear();
    scene.update(0.1F);
    require(journal.empty(), "Destroyed script must not update again.");
}

void testClearDuringUpdate()
{
    Scene scene;
    std::vector<std::string> journal;
    auto object = std::make_unique<GameObject>();
    ProbeScript& script = attach(*object);
    script.updateHook = [&journal](ScriptContext& context, float) {
        journal.push_back("clear");
        context.scene().clear();
    };
    scene.add(std::move(object));

    ProbeScript& sceneScript = attach(scene);
    sceneScript.sceneEventHook = [&journal](ScriptContext&, const SceneEvent& event) {
        if (event.type == SceneEventType::Cleared) {
            journal.push_back("cleared");
        }
    };

    scene.update(0.1F);
    require(journal == std::vector<std::string>{"clear", "cleared"}, "Clear during update must emit Cleared.");
    require(scene.count() == 0, "Clear during update must remove objects.");
    scene.update(0.1F);
    require(journal == std::vector<std::string>{"clear", "cleared"}, "Cleared event must not repeat.");
}

void testSceneDestructionStopsScripts()
{
    std::vector<std::string> journal;
    {
        Scene scene;
        auto object = std::make_unique<GameObject>();
        ProbeScript& objectScript = attach(*object);
        objectScript.stopHook = [&journal](ScriptContext&) { journal.push_back("stop object"); };
        scene.add(std::move(object));
        ProbeScript& sceneScript = attach(scene);
        sceneScript.stopHook = [&journal](ScriptContext&) { journal.push_back("stop scene"); };
        scene.update(0.0F);
    }
    require(journal == std::vector<std::string>{"stop object", "stop scene"},
        "Scene destruction must stop scripts in object-then-scene order.");
}
}

int main()
{
    try {
        testLifecycleAndOrder();
        testInputOncePerFrame();
        testContacts();
        testSceneEvents();
        testDeferredActions();
        testClearDuringUpdate();
        testSceneDestructionStopsScripts();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
