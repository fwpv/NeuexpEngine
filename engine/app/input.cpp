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
    KeyNameEntry{Key::A, "A"},
    KeyNameEntry{Key::B, "B"},
    KeyNameEntry{Key::C, "C"},
    KeyNameEntry{Key::D, "D"},
    KeyNameEntry{Key::E, "E"},
    KeyNameEntry{Key::F, "F"},
    KeyNameEntry{Key::G, "G"},
    KeyNameEntry{Key::H, "H"},
    KeyNameEntry{Key::I, "I"},
    KeyNameEntry{Key::J, "J"},
    KeyNameEntry{Key::K, "K"},
    KeyNameEntry{Key::L, "L"},
    KeyNameEntry{Key::M, "M"},
    KeyNameEntry{Key::N, "N"},
    KeyNameEntry{Key::O, "O"},
    KeyNameEntry{Key::P, "P"},
    KeyNameEntry{Key::Q, "Q"},
    KeyNameEntry{Key::R, "R"},
    KeyNameEntry{Key::S, "S"},
    KeyNameEntry{Key::T, "T"},
    KeyNameEntry{Key::U, "U"},
    KeyNameEntry{Key::V, "V"},
    KeyNameEntry{Key::W, "W"},
    KeyNameEntry{Key::X, "X"},
    KeyNameEntry{Key::Y, "Y"},
    KeyNameEntry{Key::Z, "Z"},
    KeyNameEntry{Key::Digit0, "Digit0"},
    KeyNameEntry{Key::Digit1, "Digit1"},
    KeyNameEntry{Key::Digit2, "Digit2"},
    KeyNameEntry{Key::Digit3, "Digit3"},
    KeyNameEntry{Key::Digit4, "Digit4"},
    KeyNameEntry{Key::Digit5, "Digit5"},
    KeyNameEntry{Key::Digit6, "Digit6"},
    KeyNameEntry{Key::Digit7, "Digit7"},
    KeyNameEntry{Key::Digit8, "Digit8"},
    KeyNameEntry{Key::Digit9, "Digit9"},
    KeyNameEntry{Key::Escape, "Escape"},
    KeyNameEntry{Key::Enter, "Enter"},
    KeyNameEntry{Key::Tab, "Tab"},
    KeyNameEntry{Key::Backspace, "Backspace"},
    KeyNameEntry{Key::Space, "Space"},
    KeyNameEntry{Key::Minus, "Minus"},
    KeyNameEntry{Key::Equal, "Equal"},
    KeyNameEntry{Key::LeftBracket, "LeftBracket"},
    KeyNameEntry{Key::RightBracket, "RightBracket"},
    KeyNameEntry{Key::Backslash, "Backslash"},
    KeyNameEntry{Key::Semicolon, "Semicolon"},
    KeyNameEntry{Key::Apostrophe, "Apostrophe"},
    KeyNameEntry{Key::Grave, "Grave"},
    KeyNameEntry{Key::Comma, "Comma"},
    KeyNameEntry{Key::Period, "Period"},
    KeyNameEntry{Key::Slash, "Slash"},
    KeyNameEntry{Key::InternationalBackslash, "InternationalBackslash"},
    KeyNameEntry{Key::LeftShift, "LeftShift"},
    KeyNameEntry{Key::RightShift, "RightShift"},
    KeyNameEntry{Key::LeftControl, "LeftControl"},
    KeyNameEntry{Key::RightControl, "RightControl"},
    KeyNameEntry{Key::LeftAlt, "LeftAlt"},
    KeyNameEntry{Key::RightAlt, "RightAlt"},
    KeyNameEntry{Key::LeftSuper, "LeftSuper"},
    KeyNameEntry{Key::RightSuper, "RightSuper"},
    KeyNameEntry{Key::Menu, "Menu"},
    KeyNameEntry{Key::CapsLock, "CapsLock"},
    KeyNameEntry{Key::NumLock, "NumLock"},
    KeyNameEntry{Key::ScrollLock, "ScrollLock"},
    KeyNameEntry{Key::PrintScreen, "PrintScreen"},
    KeyNameEntry{Key::Pause, "Pause"},
    KeyNameEntry{Key::Insert, "Insert"},
    KeyNameEntry{Key::Delete, "Delete"},
    KeyNameEntry{Key::Home, "Home"},
    KeyNameEntry{Key::End, "End"},
    KeyNameEntry{Key::PageUp, "PageUp"},
    KeyNameEntry{Key::PageDown, "PageDown"},
    KeyNameEntry{Key::ArrowUp, "ArrowUp"},
    KeyNameEntry{Key::ArrowDown, "ArrowDown"},
    KeyNameEntry{Key::ArrowLeft, "ArrowLeft"},
    KeyNameEntry{Key::ArrowRight, "ArrowRight"},
    KeyNameEntry{Key::F1, "F1"},
    KeyNameEntry{Key::F2, "F2"},
    KeyNameEntry{Key::F3, "F3"},
    KeyNameEntry{Key::F4, "F4"},
    KeyNameEntry{Key::F5, "F5"},
    KeyNameEntry{Key::F6, "F6"},
    KeyNameEntry{Key::F7, "F7"},
    KeyNameEntry{Key::F8, "F8"},
    KeyNameEntry{Key::F9, "F9"},
    KeyNameEntry{Key::F10, "F10"},
    KeyNameEntry{Key::F11, "F11"},
    KeyNameEntry{Key::F12, "F12"},
    KeyNameEntry{Key::F13, "F13"},
    KeyNameEntry{Key::F14, "F14"},
    KeyNameEntry{Key::F15, "F15"},
    KeyNameEntry{Key::F16, "F16"},
    KeyNameEntry{Key::F17, "F17"},
    KeyNameEntry{Key::F18, "F18"},
    KeyNameEntry{Key::F19, "F19"},
    KeyNameEntry{Key::F20, "F20"},
    KeyNameEntry{Key::F21, "F21"},
    KeyNameEntry{Key::F22, "F22"},
    KeyNameEntry{Key::F23, "F23"},
    KeyNameEntry{Key::F24, "F24"},
    KeyNameEntry{Key::Numpad0, "Numpad0"},
    KeyNameEntry{Key::Numpad1, "Numpad1"},
    KeyNameEntry{Key::Numpad2, "Numpad2"},
    KeyNameEntry{Key::Numpad3, "Numpad3"},
    KeyNameEntry{Key::Numpad4, "Numpad4"},
    KeyNameEntry{Key::Numpad5, "Numpad5"},
    KeyNameEntry{Key::Numpad6, "Numpad6"},
    KeyNameEntry{Key::Numpad7, "Numpad7"},
    KeyNameEntry{Key::Numpad8, "Numpad8"},
    KeyNameEntry{Key::Numpad9, "Numpad9"},
    KeyNameEntry{Key::NumpadDecimal, "NumpadDecimal"},
    KeyNameEntry{Key::NumpadDivide, "NumpadDivide"},
    KeyNameEntry{Key::NumpadMultiply, "NumpadMultiply"},
    KeyNameEntry{Key::NumpadSubtract, "NumpadSubtract"},
    KeyNameEntry{Key::NumpadAdd, "NumpadAdd"},
    KeyNameEntry{Key::NumpadEnter, "NumpadEnter"},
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
        if (event.type == EventType::MouseMoved || !hasMousePosition) {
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
