#include "platform_input.h"
#include "app/input.h"
#include "app/platform.h"

#include <chrono>
#include <utility>
#include <vector>

namespace Platform
{
namespace
{
NeuexpEngine::InputState inputState;
std::vector<NeuexpEngine::Event> pendingEvents;
}

const NeuexpEngine::InputState& input()
{
    return inputState;
}

const std::vector<NeuexpEngine::Event>& events()
{
    return inputState.events();
}

bool isKeyDown(Key key)
{
    return inputState.key(key).down;
}

bool isKeyPressed(Key key)
{
    return inputState.key(key).pressed;
}

bool isKeyReleased(Key key)
{
    return inputState.key(key).released;
}

namespace Detail
{
void queueEvent(NeuexpEngine::Event event)
{
    event.time = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    pendingEvents.push_back(std::move(event));
}

void queueEvent(NeuexpEngine::EventType type)
{
    NeuexpEngine::Event event;
    event.type = type;
    queueEvent(std::move(event));
}

void finishInputFrame()
{
    inputState.beginFrame();
    for (auto& event : pendingEvents) {
        inputState.handleEvent(std::move(event));
    }
    pendingEvents.clear();
}

void resetInput()
{
    inputState = {};
    pendingEvents.clear();
}
}
}
