#include "app/application.h"
#include "app/entry_point.h"
#include "app/input.h"
#include "app/platform.h"
#include "assets.h"
#include "audio.h"
#include "core/resources.h"
#include "game.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>

namespace
{
constexpr char WindowTitle[] = "Nehopio";
// Шаг физики в секундах и его частота для заголовка: 60, 90, 120 или ноль —
// переменный шаг с ограничением dT в 1/60 секунды.
constexpr std::array<float, 4> PhysicsSteps{1.0F / 60.0F, 1.0F / 90.0F, 1.0F / 120.0F, 0};
constexpr std::array<int, 4> PhysicsRates{60, 90, 120, 0};
constexpr std::size_t VariableStep = 3;
constexpr double SoftwareFrameLimit = 100.0;

const char* frameRateModeName(NeuexpEngine::FrameRateMode mode)
{
    switch (mode) {
    case NeuexpEngine::FrameRateMode::VSync:
        return "VSYNC";
    case NeuexpEngine::FrameRateMode::Limit:
        return "LIMIT";
    case NeuexpEngine::FrameRateMode::Unlimited:
        return "UNLIM";
    }
    return "LIMIT";
}

class NehopioApplication final : public NeuexpEngine::Application
{
private:
    bool onStart(Platform::Error& error) override
    {
        if (!initializeRenderer(error)) {
            return false;
        }
        NeuexpEngine::ResourceFiles files;
        NeuexpEngine::ResourceError failure;
        if (!files.initialize(failure) || !assets.load(renderer(), files, failure)
            || !game.load(assets, files, failure)) {
            error = Platform::Error{WindowTitle, failure.message, std::optional<int>{}};
            return false;
        }
        if (!audio.load(files, failure)) {
            error = Platform::Error{WindowTitle, failure.message, std::optional<int>{}};
            return false;
        }
        return true;
    }

    bool onInput(const NeuexpEngine::FrameInfo& frame, Platform::Error&) override
    {
        // Одноразовые действия читаются из снимка ввода: флаг pressed действует один кадр
        // и не зависит от того, сколько шагов симуляции успело начаться в этом кадре.
        // Обработка находится здесь, потому что обновление на паузе не вызывается.
        const auto& input = Platform::input();
        if (input.key(NeuexpEngine::Key::Escape).pressed) {
            requestExit();
        }
        if (input.key(NeuexpEngine::Key::R).pressed) {
            game.restart();
        }
        if (input.key(NeuexpEngine::Key::P).pressed) {
            setPaused(!isPaused());
        }
        if (input.key(NeuexpEngine::Key::V).pressed) {
            cycleFrameRateMode();
        }
        if (input.key(NeuexpEngine::Key::B).pressed) {
            cyclePhysicsStep();
        }
        // Прыжок запоминается до первого шага: при коротком кадре шагов может не быть,
        // и нажатие не должно пропасть.
        if (!isPaused() && !frame.window.minimized
            && (input.key(NeuexpEngine::Key::Space).pressed || input.key(NeuexpEngine::Key::ArrowUp).pressed
                || input.key(NeuexpEngine::Key::W).pressed)) {
            jumpRequested = true;
        }
        return true;
    }

    bool onUpdate(const NeuexpEngine::FrameInfo& frame, Platform::Error& error) override
    {
        const auto& input = Platform::input();
        Nehopio::Controls controls;
        controls.left = input.key(NeuexpEngine::Key::ArrowLeft).down || input.key(NeuexpEngine::Key::A).down;
        controls.right = input.key(NeuexpEngine::Key::ArrowRight).down || input.key(NeuexpEngine::Key::D).down;
        // Нажатие прыжка достаётся первому шагу после нажатия и больше не повторяется.
        controls.jump = jumpRequested;
        jumpRequested = false;
        controls.jumpHeld = input.key(NeuexpEngine::Key::Space).down || input.key(NeuexpEngine::Key::ArrowUp).down
            || input.key(NeuexpEngine::Key::W).down;
        NeuexpEngine::ResourceError failure;
        if (!game.update(frame.deltaTime, controls, failure)) {
            error = Platform::Error{WindowTitle, failure.message, std::optional<int>{}};
            return false;
        }
        // Звуки относятся к текущему обновлению: список очищается в начале следующего.
        for (const Nehopio::Sound sound : game.sounds()) {
            audio.play(sound);
        }
        audio.update();
        return true;
    }

    bool onPrepareFrame(const NeuexpEngine::FrameInfo& frame, Platform::Error& error) override
    {
        if (frame.window.minimized) {
            return true;
        }
        if (!refreshTitle(frame, error)) {
            return false;
        }
        NeuexpEngine::CameraError cameraError;
        if (!game.prepareView(frame.window.width, frame.window.height, cameraError)) {
            error = Platform::Error{WindowTitle, "Cannot calculate the camera view.", std::optional<int>{}};
            return false;
        }
        return true;
    }

    bool onRender(const NeuexpEngine::FrameInfo& frame, Platform::Error& error) override
    {
        beginFrame(frame.window.width, frame.window.height, NeuexpEngine::Color{0.33F, 0.62F, 0.93F});
        NeuexpEngine::ResourceError failure;
        if (!game.draw(renderer(), assets, frame.paused, failure)) {
            error = Platform::Error{WindowTitle, failure.message, std::optional<int>{}};
            return false;
        }
        return endFrame(error);
    }

    void cycleFrameRateMode()
    {
        using NeuexpEngine::FrameRateMode;
        const FrameRateMode current = frameRateMode();
        Platform::Error rateError;
        bool success;
        if (current == FrameRateMode::VSync) {
            success = setFrameRateMode(FrameRateMode::Limit, rateError);
        } else if (current == FrameRateMode::Limit && frameRateLimit() > 0) {
            // Если драйвер не даёт выключить VSync, снимаем только программный предел.
            success = setFrameRateMode(FrameRateMode::Unlimited, rateError)
                || setTargetFramesPerSecond(0, rateError);
        } else {
            // При недоступном VSync движок вернётся в Limit с восстановленным пределом.
            success = setTargetFramesPerSecond(SoftwareFrameLimit, rateError)
                && setFrameRateMode(FrameRateMode::VSync, rateError);
        }
        if (!success) {
            Platform::reportError(rateError, false);
            return;
        }
        titleDirty = true;
    }

    void cyclePhysicsStep()
    {
        const std::size_t next = (physicsStepIndex + 1) % PhysicsSteps.size();
        Platform::Error stepError;
        if (!setFixedStepTime(PhysicsSteps[next], stepError)) {
            Platform::reportError(stepError, false);
            return;
        }
        physicsStepIndex = next;
        titleDirty = true;
    }

    bool refreshTitle(const NeuexpEngine::FrameInfo& frame, Platform::Error& error)
    {
        if (frame.fpsUpdated && frame.framesPerSecond > 0) {
            displayedFps = static_cast<int>(std::round(frame.framesPerSecond));
            titleDirty = true;
        }
        if (!titleDirty) {
            return true;
        }
        const int rate = PhysicsRates[physicsStepIndex];
        std::string physics = "VAR";
        if (rate != 0) {
            physics = std::to_string(rate);
        }
        const char* mode = frameRateModeName(frameRateMode());
        if (frameRateMode() == NeuexpEngine::FrameRateMode::Limit && frameRateLimit() == 0) {
            mode = "UNLIM";
        }
        const std::string title = std::string(WindowTitle) + " | " + std::to_string(displayedFps)
            + " FPS | " + mode + " | PHYS " + physics;
        if (!Platform::setWindowTitle(title, error)) {
            return false;
        }
        titleDirty = false;
        return true;
    }

    bool onStop(Platform::Error&) override
    {
        audio.shutdown();
        return true;
    }

    Nehopio::Assets assets;
    Nehopio::Game game;
    Nehopio::Audio audio;
    bool jumpRequested = false;
    bool titleDirty = true;
    int displayedFps = 0;
    std::size_t physicsStepIndex = VariableStep;
};
}

int NeuexpEngine::applicationMain()
{
    NehopioApplication application;
    NeuexpEngine::ApplicationOptions options;
    options.window.width = 1280;
    options.window.height = 720;
    options.window.minimumWidth = 960;
    options.window.minimumHeight = 540;
    options.window.title = WindowTitle;
    options.maxDeltaTime = 0.1F;
    options.frameRateMode = NeuexpEngine::FrameRateMode::VSync;
    options.targetFramesPerSecond = SoftwareFrameLimit;
    // По умолчанию переменный шаг: при нехватке FPS симуляция замедляется вместе
    // с отрисовкой, а dT не превышает 1/60. Клавиша B переключает фиксированные 60/90/120.
    options.fixedStepTime = PhysicsSteps[VariableStep];
    options.variableStepMaxDeltaTime = 1.0F / 60.0F;
    options.maxFixedSteps = 6;
    Platform::Error error;
    if (!application.run(options, error)) {
        Platform::reportError(error);
        return 1;
    }
    return 0;
}
