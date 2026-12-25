#include "input.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace NeuexpEngine
{
namespace
{
template<class Enum, std::size_t Size>
ButtonState* findState(std::array<ButtonState, Size>& states, Enum value)
{
    const auto index = static_cast<std::size_t>(value);
    return index > 0 && index < Size ? &states[index] : nullptr;
}

void updateButton(ButtonState* state, bool down)
{
    if (state) {
        if (down && !state->down) {
            state->pressed = true;
        }
        if (!down && state->down) {
            state->released = true;
        }
        state->down = down;
    }
}

struct KeyNameEntry
{
    Key key;
    const char* name;
};

constexpr KeyNameEntry KeyNames[] =
{
    {Key::A, "A"},
    {Key::B, "B"},
    {Key::C, "C"},
    {Key::D, "D"},
    {Key::E, "E"},
    {Key::F, "F"},
    {Key::G, "G"},
    {Key::H, "H"},
    {Key::I, "I"},
    {Key::J, "J"},
    {Key::K, "K"},
    {Key::L, "L"},
    {Key::M, "M"},
    {Key::N, "N"},
    {Key::O, "O"},
    {Key::P, "P"},
    {Key::Q, "Q"},
    {Key::R, "R"},
    {Key::S, "S"},
    {Key::T, "T"},
    {Key::U, "U"},
    {Key::V, "V"},
    {Key::W, "W"},
    {Key::X, "X"},
    {Key::Y, "Y"},
    {Key::Z, "Z"},
    {Key::Digit0, "Digit0"},
    {Key::Digit1, "Digit1"},
    {Key::Digit2, "Digit2"},
    {Key::Digit3, "Digit3"},
    {Key::Digit4, "Digit4"},
    {Key::Digit5, "Digit5"},
    {Key::Digit6, "Digit6"},
    {Key::Digit7, "Digit7"},
    {Key::Digit8, "Digit8"},
    {Key::Digit9, "Digit9"},
    {Key::Escape, "Escape"},
    {Key::Enter, "Enter"},
    {Key::Tab, "Tab"},
    {Key::Backspace, "Backspace"},
    {Key::Space, "Space"},
    {Key::Minus, "Minus"},
    {Key::Equal, "Equal"},
    {Key::LeftBracket, "LeftBracket"},
    {Key::RightBracket, "RightBracket"},
    {Key::Backslash, "Backslash"},
    {Key::Semicolon, "Semicolon"},
    {Key::Apostrophe, "Apostrophe"},
    {Key::Grave, "Grave"},
    {Key::Comma, "Comma"},
    {Key::Period, "Period"},
    {Key::Slash, "Slash"},
    {Key::InternationalBackslash, "InternationalBackslash"},
    {Key::LeftShift, "LeftShift"},
    {Key::RightShift, "RightShift"},
    {Key::LeftControl, "LeftControl"},
    {Key::RightControl, "RightControl"},
    {Key::LeftAlt, "LeftAlt"},
    {Key::RightAlt, "RightAlt"},
    {Key::LeftSuper, "LeftSuper"},
    {Key::RightSuper, "RightSuper"},
    {Key::Menu, "Menu"},
    {Key::CapsLock, "CapsLock"},
    {Key::NumLock, "NumLock"},
    {Key::ScrollLock, "ScrollLock"},
    {Key::PrintScreen, "PrintScreen"},
    {Key::Pause, "Pause"},
    {Key::Insert, "Insert"},
    {Key::Delete, "Delete"},
    {Key::Home, "Home"},
    {Key::End, "End"},
    {Key::PageUp, "PageUp"},
    {Key::PageDown, "PageDown"},
    {Key::ArrowUp, "ArrowUp"},
    {Key::ArrowDown, "ArrowDown"},
    {Key::ArrowLeft, "ArrowLeft"},
    {Key::ArrowRight, "ArrowRight"},
    {Key::F1, "F1"},
    {Key::F2, "F2"},
    {Key::F3, "F3"},
    {Key::F4, "F4"},
    {Key::F5, "F5"},
    {Key::F6, "F6"},
    {Key::F7, "F7"},
    {Key::F8, "F8"},
    {Key::F9, "F9"},
    {Key::F10, "F10"},
    {Key::F11, "F11"},
    {Key::F12, "F12"},
    {Key::F13, "F13"},
    {Key::F14, "F14"},
    {Key::F15, "F15"},
    {Key::F16, "F16"},
    {Key::F17, "F17"},
    {Key::F18, "F18"},
    {Key::F19, "F19"},
    {Key::F20, "F20"},
    {Key::F21, "F21"},
    {Key::F22, "F22"},
    {Key::F23, "F23"},
    {Key::F24, "F24"},
    {Key::Numpad0, "Numpad0"},
    {Key::Numpad1, "Numpad1"},
    {Key::Numpad2, "Numpad2"},
    {Key::Numpad3, "Numpad3"},
    {Key::Numpad4, "Numpad4"},
    {Key::Numpad5, "Numpad5"},
    {Key::Numpad6, "Numpad6"},
    {Key::Numpad7, "Numpad7"},
    {Key::Numpad8, "Numpad8"},
    {Key::Numpad9, "Numpad9"},
    {Key::NumpadDecimal, "NumpadDecimal"},
    {Key::NumpadDivide, "NumpadDivide"},
    {Key::NumpadMultiply, "NumpadMultiply"},
    {Key::NumpadSubtract, "NumpadSubtract"},
    {Key::NumpadAdd, "NumpadAdd"},
    {Key::NumpadEnter, "NumpadEnter"}
};

static_assert(sizeof(KeyNames) / sizeof(KeyNames[0]) + 1
    == static_cast<std::size_t>(Key::Count), "Every key except Unknown must have a name.");
}

const char* keyName(Key key)
{
    for (const KeyNameEntry& entry : KeyNames) {
        if (entry.key == key) {
            return entry.name;
        }
    }
    return "Unknown";
}

bool keyFromName(std::string_view name, Key& key)
{
    for (const KeyNameEntry& entry : KeyNames) {
        if (name == entry.name) {
            key = entry.key;
            return true;
        }
    }
    return false;
}

void InputState::beginFrame()
{
    for (auto& state : keys) {
        state.pressed = state.released = false;
    }
    for (auto& state : buttons) {
        state.pressed = state.released = false;
    }
    mouseState.deltaX = mouseState.deltaY = 0;
    mouseState.wheelX = mouseState.wheelY = 0;
    frameText.clear();
    frameEvents.clear();
}

void InputState::releaseButtons(const Event& cause, bool keyboard)
{
    // События отмены следуют за событием потери фокуса или захвата.
    if (keyboard) {
        for (std::size_t index = 1; index < keys.size(); ++index) {
            if (keys[index].down) {
                Event release;
                release.type = EventType::KeyReleased;
                release.key = static_cast<Key>(index);
                release.canceled = true;
                release.time = cause.time;
                handleEvent(release);
            }
        }
    }
    for (std::size_t index = 1; index < buttons.size(); ++index) {
        if (buttons[index].down) {
            Event release;
            release.type = EventType::MouseReleased;
            release.button = static_cast<MouseButton>(index);
            release.x = mouseState.x;
            release.y = mouseState.y;
            release.canceled = true;
            release.time = cause.time;
            release.modifiers = modifierState;
            handleEvent(release);
        }
    }
}

void InputState::handleEvent(Event event)
{
    if (event.type == EventType::LockStateChanged) {
        modifierState.capsLock = event.modifiers.capsLock;
        modifierState.numLock = event.modifiers.numLock;
    }
    if (event.type == EventType::KeyPressed || event.type == EventType::KeyReleased) {
        auto* state = findState(keys, event.key);
        if (event.type == EventType::KeyPressed) {
            // Повтор относится к удерживаемой клавише; после отмены начинается новое нажатие.
            event.repeat = state && state->down;
        }
        updateButton(state, event.type == EventType::KeyPressed);
        // Стороны модификатора независимы: отпускание левого Shift не снимает правый.
        if (event.key == Key::LeftShift || event.key == Key::RightShift) {
            event.modifiers.shift = key(Key::LeftShift).down || key(Key::RightShift).down;
        }
        if (event.key == Key::LeftControl || event.key == Key::RightControl) {
            event.modifiers.control = key(Key::LeftControl).down || key(Key::RightControl).down;
        }
        if (event.key == Key::LeftAlt || event.key == Key::RightAlt) {
            event.modifiers.alt = key(Key::LeftAlt).down || key(Key::RightAlt).down;
        }
        if (event.key == Key::LeftSuper || event.key == Key::RightSuper) {
            event.modifiers.super = key(Key::LeftSuper).down || key(Key::RightSuper).down;
        }
        modifierState = event.modifiers;
    }
    if (event.type == EventType::MouseMoved || event.type == EventType::MousePressed
        || event.type == EventType::MouseReleased || event.type == EventType::MouseWheel
        || event.type == EventType::MouseEntered) {
        if (event.type == EventType::MouseMoved && hasMousePosition) {
            event.deltaX = event.x - motionX;
            event.deltaY = event.y - motionY;
            mouseState.deltaX += event.deltaX;
            mouseState.deltaY += event.deltaY;
        }
        if (event.type == EventType::MouseMoved || event.type == EventType::MouseEntered || !hasMousePosition) {
            motionX = event.x;
            motionY = event.y;
        }
        mouseState.x = event.x;
        mouseState.y = event.y;
        hasMousePosition = true;
        modifierState = event.modifiers;
    }
    if (event.type == EventType::MousePressed || event.type == EventType::MouseReleased) {
        updateButton(findState(buttons, event.button), event.type == EventType::MousePressed);
    }
    if (event.type == EventType::MouseWheel) {
        mouseState.wheelX += event.wheelX;
        mouseState.wheelY += event.wheelY;
    }
    if (event.type == EventType::TextInput) {
        frameText += event.text;
    }
    if (event.type == EventType::MouseEntered || event.type == EventType::MouseLeft) {
        mouseState.inside = event.type == EventType::MouseEntered;
    }
    if (event.type == EventType::FocusGained) {
        hasFocus = true;
        modifierState = event.modifiers;
    }
    const bool lostFocus = event.type == EventType::FocusLost
        || event.type == EventType::WindowMinimized || event.type == EventType::WindowDestroyed;
    frameEvents.push_back(event);
    if (lostFocus || event.type == EventType::MouseCaptureLost) {
        if (lostFocus) {
            hasFocus = false;
        }
        releaseButtons(event, lostFocus);
        if (lostFocus) {
            modifierState = {};
            hasMousePosition = false;
        }
        if (event.type == EventType::WindowDestroyed || event.type == EventType::WindowMinimized) {
            mouseState.inside = false;
        }
    }
}

ButtonState InputState::key(Key value) const
{
    const auto index = static_cast<std::size_t>(value);
    return index > 0 && index < keys.size() ? keys[index] : ButtonState{};
}

ButtonState InputState::button(MouseButton value) const
{
    const auto index = static_cast<std::size_t>(value);
    return index > 0 && index < buttons.size() ? buttons[index] : ButtonState{};
}

const MouseState& InputState::mouse() const
{
    return mouseState;
}

const Modifiers& InputState::modifiers() const
{
    return modifierState;
}

const std::vector<Event>& InputState::events() const
{
    return frameEvents;
}

const std::string& InputState::text() const
{
    return frameText;
}

bool InputState::focused() const
{
    return hasFocus;
}
}
