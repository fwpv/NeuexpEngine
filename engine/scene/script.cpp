#include "script.h"
#include "object.h"

namespace NeuexpEngine
{
ScriptContext::ScriptContext(Scene& scene, GameObject* owner)
    : ownerScene(&scene)
    , ownerObject(owner)
{
}

ObjectId ScriptContext::ownerId() const
{
    return ownerObject ? ownerObject->id() : 0;
}
}
