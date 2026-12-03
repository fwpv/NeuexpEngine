#include "game.h"
#include "app/entry_point.h"
#include "app/application.h"
#include "entities.h"
#include "app/input.h"
#include "core/math2d.h"
#include "app/platform.h"
#include "scene.h"
#include "graphics/renderer.h"
#include "core/camera.h"
#include "graphics/ui_view.h"

#include <cmath>
#include <optional>
#include <string>

namespace
{
const std::string WindowTitle = "ORBITAL // SECTOR 09";

Game::InputState readInput()
{
    return Game::InputState{
        Platform::isKeyDown(Platform::Key::ArrowUp) || Platform::isKeyDown(Platform::Key::W),
        Platform::isKeyDown(Platform::Key::ArrowDown) || Platform::isKeyDown(Platform::Key::S),
        Platform::isKeyDown(Platform::Key::ArrowLeft) || Platform::isKeyDown(Platform::Key::A),
        Platform::isKeyDown(Platform::Key::ArrowRight) || Platform::isKeyDown(Platform::Key::D),
        Platform::isKeyDown(Platform::Key::Space)
    };
}

class CircleApplication final : public NeuexpEngine::Application
{
private:
    bool onStart(Platform::Error& error) override
    {
        return initializeRenderer(error);
    }

    bool onInput(const NeuexpEngine::FrameInfo&, Platform::Error&) override
    {
        if (Platform::isKeyDown(Platform::Key::Escape)) {
            requestExit();
        }
        if (Platform::isKeyPressed(Platform::Key::P)) {
            setPaused(!isPaused());
            titleDirty = true;
        }
        if (Platform::isKeyPressed(Platform::Key::V)) {
            const NeuexpEngine::FrameRateMode next =
                frameRateMode() == NeuexpEngine::FrameRateMode::VSync
                ? NeuexpEngine::FrameRateMode::Limit
                : NeuexpEngine::FrameRateMode::VSync;
            Platform::Error error;
            if (!setFrameRateMode(next, error)) {
                Platform::reportError(error, false);
            }
            titleDirty = true;
        }
        return true;
    }

    bool onUpdate(const NeuexpEngine::FrameInfo& frame, Platform::Error&) override
    {
        scene.update(readInput(), static_cast<float>(frame.elapsedTime), frame.deltaTime);
        return true;
    }

    bool onPrepareFrame(const NeuexpEngine::FrameInfo& frame, Platform::Error&) override
    {
        if (frame.fpsUpdated || titleDirty) {
            const int fps = static_cast<int>(std::round(frame.framesPerSecond));
            const std::string syncStatus =
                frameRateMode() == NeuexpEngine::FrameRateMode::VSync ? "on"
                : frameRateMode() == NeuexpEngine::FrameRateMode::Limit ? "off" : "unlimited";
            const std::string title = WindowTitle + " | FPS: " + std::to_string(fps) +
                (frame.paused ? " | PAUSED" : "") + " | VSync: " + syncStatus + " | P: pause | V: VSync";
            Platform::Error error;
            if (!Platform::setWindowTitle(title, error)) {
                Platform::reportError(error, false);
            }
            titleDirty = false;
        }
        return true;
    }

    bool onRender(const NeuexpEngine::FrameInfo& frame, Platform::Error& error) override
    {
        const NeuexpEngine::Size2 worldSize = scene.size();
        const NeuexpEngine::Camera2 camera = {NeuexpEngine::Vector2{worldSize.width / 2, worldSize.height / 2},
            1, worldSize, NeuexpEngine::ViewportMode::Fit};
        NeuexpEngine::CameraView worldView;
        NeuexpEngine::UiView hudView;
        NeuexpEngine::CameraError cameraError;
        if (!camera.createView(NeuexpEngine::Viewport{0, 0, frame.window.width, frame.window.height}, worldView, cameraError)) {
            error = Platform::Error{"Camera2::createView",
                "Could not calculate the world view. CameraError: " + std::to_string(static_cast<int>(cameraError)),
                std::nullopt};
            return false;
        }
        NeuexpEngine::UiError uiError;
        if (!NeuexpEngine::UiCanvas{static_cast<float>(worldView.viewport.width) / worldSize.width}
                .createView(worldView.viewport, hudView, uiError)) {
            error = Platform::Error{"UiCanvas::createView",
                "Could not calculate the interface view. UiError: " + std::to_string(static_cast<int>(uiError)),
                std::nullopt};
            return false;
        }

        const float time = static_cast<float>(frame.elapsedTime);
        NeuexpEngine::Renderer2D& drawing = getRenderer();
        beginFrame(frame.window.width, frame.window.height, NeuexpEngine::Color{0.004f, 0.008f, 0.025f, 1.0f});
        drawing.setWorldView(worldView);
        scene.drawWorld(drawing, time);
        drawing.setUiView(hudView);
        scene.drawHud(drawing, time);
        return endFrame(error);
    }

    Game::Scene scene;
    bool titleDirty = true;
};
}

int Game::run()
{
    NeuexpEngine::ApplicationOptions options;
    options.window.width = 800;
    options.window.height = 600;
    options.window.resizable = false;
    options.window.title = WindowTitle;
    options.maxDeltaTime = 0.08f;
    options.targetFramesPerSecond = 120.0;
    CircleApplication application;
    Platform::Error failure;
    const bool success = application.run(options, failure);
    if (!success) {
        Platform::reportError(failure);
    }
    return success ? 0 : 1;
}

int NeuexpEngine::applicationMain()
{
    return Game::run();
}
