#include "app/application.h"
#include "app/entry_point.h"
#include "app/events.h"
#include "app/input.h"
#include "app/platform.h"
#include "core/camera.h"
#include "core/geometry.h"
#include "core/math2d.h"
#include "graphics/renderer.h"
#include "graphics/ui_view.h"

#include <array>
#include <cstddef>
#include <optional>
#include <sstream>
#include <string>

namespace
{
using NeuexpEngine::Color;
using NeuexpEngine::Key;

// Короткие подписи клавиш помещаются в квадратик 40x40 встроенным шрифтом 5x7.
// Порядок подписей совпадает с порядком значений Key.
constexpr std::array<const char*, static_cast<std::size_t>(Key::Count)> KeyLabels = {
    "",
    "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
    "Esc", "Enter", "Tab", "Bksp", "Space",
    "-", "=", "LBrk", "RBrk", "Bslash", "Semi", "Apos", "Grave", "Comma", "Period", "/", "ISO",
    "LShift", "RShift", "LCtrl", "RCtrl", "LAlt", "RAlt", "LWin", "RWin",
    "Menu", "Caps", "NumLk", "ScrLk", "PrtSc", "Pause",
    "Insert", "Delete", "Home", "End", "PgUp", "PgDn", "Up", "Down", "Left", "Right",
    "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
    "F13", "F14", "F15", "F16", "F17", "F18", "F19", "F20", "F21", "F22", "F23", "F24",
    "Num0", "Num1", "Num2", "Num3", "Num4", "Num5", "Num6", "Num7", "Num8", "Num9",
    "Num.", "Num/", "NumMul", "Num-", "Num+", "NumEnt"
};

// Порядок подписей совпадает с порядком значений MouseButton.
constexpr std::array<const char*, static_cast<std::size_t>(NeuexpEngine::MouseButton::Count)> MouseButtonLabels = {
    "", "LMB", "RMB", "MMB", "MB4", "MB5"
};

class InputApplication final : public NeuexpEngine::Application
{
private:
    bool onStart(Platform::Error& error) override
    {
        return initializeRenderer(error);
    }

    bool onInput(const NeuexpEngine::FrameInfo& frame, Platform::Error&) override
    {
        const auto& input = Platform::input();
        for (const auto& event : Platform::events()) {
            events.dispatch(event);
        }
        // Вспышки используют реальные часы, а переходы сохраняются
        // даже в кадре без отрисовки.
        constexpr double FlashDurationSeconds = 0.2;
        for (std::size_t index = 1; index < pressedUntil.size(); ++index) {
            const auto state = input.key(static_cast<NeuexpEngine::Key>(index));
            if (state.pressed) {
                pressedUntil[index] = frame.realTime + FlashDurationSeconds;
            }
            if (state.released) {
                releasedUntil[index] = frame.realTime + FlashDurationSeconds;
            }
        }
        titleDirty = titleDirty || !Platform::events().empty();
        return true;
    }

    bool onPrepareFrame(const NeuexpEngine::FrameInfo& frame, Platform::Error& error) override
    {
        const auto& input = Platform::input();
        const auto& mouse = input.mouse();
        if (titleDirty || frame.fpsUpdated) {
            std::ostringstream title;
            title << "Input | focus=" << input.focused() << " | key=" << lastKey
                << " | mouse=" << mouse.x << ',' << mouse.y << " delta=" << mouse.deltaX << ',' << mouse.deltaY
                << " | wheel=" << mouse.wheelX << ',' << mouse.wheelY << " | text=" << text
                << " | FPS=" << static_cast<int>(frame.framesPerSecond + 0.5);
            if (!Platform::setWindowTitle(title.str(), error)) {
                return false;
            }
            titleDirty = false;
        }
        return true;
    }

    bool onRender(const NeuexpEngine::FrameInfo& frame, Platform::Error& error) override
    {
        const auto& window = frame.window;
        const auto& input = Platform::input();
        const auto& mouse = input.mouse();
        const double now = frame.realTime;
        if (window.width > 0 && window.height > 0) {
            NeuexpEngine::UiView view;
            NeuexpEngine::UiError uiError;
            if (!NeuexpEngine::UiCanvas{}.createView(NeuexpEngine::Viewport{0, 0, window.width, window.height}, view, uiError)) {
                error = Platform::Error{"UiCanvas::createView",
                    "Could not calculate the input view. UiError: " + std::to_string(static_cast<int>(uiError)), std::nullopt};
                return false;
            }
            beginFrame(frame.window.width, frame.window.height, Color{0.04F, 0.05F, 0.08F});
            drawing.setUiView(view);
            constexpr int Columns = 16;
            constexpr float GridLeft = 20;
            constexpr float CellStep = 48;
            constexpr float CellSize = 40;
            constexpr float LabelPixel = 1;
            constexpr float LabelHeight = 7 * LabelPixel;
            const Color LabelColor{0.92F, 0.95F, 1};
            const Color DarkLabelColor{0.05F, 0.06F, 0.08F};
            for (std::size_t index = 1; index < pressedUntil.size(); ++index) {
                const auto state = input.key(static_cast<NeuexpEngine::Key>(index));
                const float x = GridLeft + static_cast<float>((index - 1) % Columns) * CellStep;
                const float y = 20.0f + static_cast<float>((index - 1) / Columns) * CellStep;
                const bool flashing = releasedUntil[index] > now || pressedUntil[index] > now;
                if (releasedUntil[index] > now) {
                    drawing.drawRectangle(NeuexpEngine::Rect{x, y, CellSize, CellSize}, Color{1, 0.5F, 0.1F});
                } else if (pressedUntil[index] > now) {
                    drawing.drawRectangle(NeuexpEngine::Rect{x, y, CellSize, CellSize}, Color{0.2F, 1, 0.3F});
                } else {
                    drawing.drawRectangle(NeuexpEngine::Rect{x, y, CellSize, CellSize}, state.down ? Color{0.15F, 0.25F, 1} : Color{0.15F, 0.25F, 0.35F});
                }
                drawing.drawDebugText(KeyLabels[index], NeuexpEngine::Vector2{x + CellSize / 2, y + (CellSize - LabelHeight) / 2},
                    flashing ? DarkLabelColor : LabelColor, LabelPixel, NeuexpEngine::TextAlignment::Center);
            }
            for (int index = 1; index < static_cast<int>(NeuexpEngine::MouseButton::Count); ++index) {
                const auto state = input.button(static_cast<NeuexpEngine::MouseButton>(index));
                const Color color = {state.released ? 1.0F : 0.1F,
                    state.pressed ? 1.0F : 0.3F, state.down ? 1.0F : 0.4F};
                const float x = GridLeft + static_cast<float>(index - 1) * CellStep;
                const float y = 420.0f;
                drawing.drawRectangle(NeuexpEngine::Rect{x, y, CellSize, CellSize}, color);
                drawing.drawDebugText(MouseButtonLabels[static_cast<std::size_t>(index)], NeuexpEngine::Vector2{x + CellSize / 2, y + (CellSize - LabelHeight) / 2},
                    state.pressed || state.released ? DarkLabelColor : LabelColor, LabelPixel, NeuexpEngine::TextAlignment::Center);
            }
            constexpr float CursorSize = 8;
            drawing.drawRectangle(NeuexpEngine::Rect{static_cast<float>(mouse.x) - CursorSize / 2, static_cast<float>(mouse.y) - CursorSize / 2,
                CursorSize, CursorSize}, Color{1, 1, 1});
            return endFrame(error);
        }
        return true;
    }

    NeuexpEngine::Renderer2D& drawing = renderer();
    std::array<double, static_cast<std::size_t>(NeuexpEngine::Key::Count)> pressedUntil = {};
    std::array<double, static_cast<std::size_t>(NeuexpEngine::Key::Count)> releasedUntil = {};
    std::string text;
    int lastKey = 0;
    NeuexpEngine::EventDispatcher events;
    // Подписки уничтожаются до данных, используемых обработчиками.
    NeuexpEngine::EventSubscription keySubscription = events.subscribe([this](const NeuexpEngine::Event& event) {
        if (event.type == NeuexpEngine::EventType::KeyPressed || event.type == NeuexpEngine::EventType::KeyReleased) {
            lastKey = static_cast<int>(event.key);
        }
    });
    NeuexpEngine::EventSubscription textSubscription = events.subscribe(NeuexpEngine::EventType::TextInput, [this](const NeuexpEngine::Event& event) {
        text = event.text;
    });
    bool titleDirty = true;
};
}

int NeuexpEngine::applicationMain()
{
    NeuexpEngine::ApplicationOptions options;
    options.window.title = "Input demo";
    options.window.width = 900;
    options.window.height = 500;
    options.targetFramesPerSecond = 100.0;
    InputApplication application;
    Platform::Error failure;
    const bool success = application.run(options, failure);
    if (!success) {
        Platform::reportError(failure);
    }
    return success ? 0 : 1;
}
