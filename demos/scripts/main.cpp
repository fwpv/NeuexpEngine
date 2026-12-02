#include "app/application.h"
#include "app/entry_point.h"
#include "app/input.h"
#include "app/platform.h"
#include "collision/shape.h"
#include "core/camera.h"
#include "core/geometry.h"
#include "core/math2d.h"
#include "graphics/renderer.h"
#include "graphics/ui_view.h"
#include "world.h"

#include <optional>
#include <string>

namespace
{
namespace NE = NeuexpEngine;
namespace Demo = ScriptsDemo;

constexpr char WindowTitle[] = "Scripts / behaviors";
constexpr int WindowWidth = 800;
constexpr int WindowHeight = 600;

const NE::Color Background{0.04F, 0.06F, 0.10F, 1.0F};
const NE::Color TitleColor{0.55F, 0.85F, 0.95F, 1.0F};
const NE::Color TextColor{0.88F, 0.90F, 0.94F, 1.0F};
const NE::Color HintColor{0.95F, 0.80F, 0.40F, 1.0F};

void drawShape(NE::Renderer2D& drawing, const NE::CollisionShape& shape,
    NE::Color fill, NE::Color outline)
{
    NE::DrawOptions edge;
    edge.color = outline;
    edge.lineWidth = 2;
    switch (shape.kind()) {
    case NE::CollisionShape::Kind::Circle:
        drawing.drawCircle(shape.circle(), fill);
        drawing.drawCircle(shape.circle(), edge, NE::ShapeFill::Outline);
        break;
    case NE::CollisionShape::Kind::Rect:
        drawing.drawRectangle(shape.rect(), fill);
        drawing.drawRectangle(shape.rect(), edge, NE::ShapeFill::Outline);
        break;
    case NE::CollisionShape::Kind::Box:
        drawing.drawPolygon(shape.box().corners(), fill);
        drawing.drawPolygon(shape.box().corners(), edge, NE::ShapeFill::Outline);
        break;
    }
}

class ScriptsApplication final : public NE::Application
{
private:
    bool onStart(Platform::Error& error) override
    {
        return initializeRenderer(error);
    }

    bool onInput(const NE::FrameInfo&, Platform::Error&) override
    {
        const auto& input = Platform::getInput();
        if (input.key(NE::Key::Escape).pressed) {
            requestExit();
            return true;
        }
        if (input.key(NE::Key::R).pressed) {
            world.reset();
            return true;
        }
        if (world.outcome() == Demo::Outcome::Playing) {
            world.scene().handleInput(input);
        }
        return true;
    }

    bool onUpdate(const NE::FrameInfo& frame, Platform::Error&) override
    {
        if (world.outcome() == Demo::Outcome::Playing) {
            world.update(frame.deltaTime);
        }
        return true;
    }

    bool onRender(const NE::FrameInfo& frame, Platform::Error& error) override
    {
        NE::CameraView worldView;
        NE::CameraError cameraError;
        if (!world.scene().createView(frame.window.width, frame.window.height, worldView, cameraError)) {
            error = Platform::Error{"Scene::createView", "Cannot calculate the world view.", std::nullopt};
            return false;
        }
        NE::UiView hudView;
        NE::UiError uiError;
        if (!NE::UiCanvas{}.createView(NE::Viewport{0, 0, frame.window.width, frame.window.height},
                hudView, uiError)) {
            error = Platform::Error{"UiCanvas::createView", "Cannot calculate the interface view.", std::nullopt};
            return false;
        }

        NE::Renderer2D& drawing = getRenderer();
        beginFrame(frame.window.width, frame.window.height, Background);
        drawing.setWorldView(worldView);
        drawWorld(drawing, world.scene(), world.state());
        drawing.setUiView(hudView);
        drawHud(drawing, frame, world);
        return endFrame(error);
    }

    static void drawWorld(NE::Renderer2D& drawing, const NE::Scene& scene, const Demo::State& state)
    {
        for (const NE::GameObject* object : scene.findAll()) {
            if (!object->collider().enabled) {
                continue;
            }
            NE::Color fill{0.5F, 0.5F, 0.5F, 1.0F};
            NE::Color outline{0.8F, 0.8F, 0.8F, 1.0F};
            const std::string& group = object->group();
            if (group == "wall") {
                fill = {0.16F, 0.20F, 0.27F, 1.0F};
                outline = {0.34F, 0.42F, 0.55F, 1.0F};
            } else if (group == "exit") {
                fill = state.exitUnlocked ? NE::Color{0.20F, 0.75F, 0.40F, 0.45F}
                                          : NE::Color{0.35F, 0.35F, 0.40F, 0.35F};
                outline = state.exitUnlocked ? NE::Color{0.35F, 1.0F, 0.55F, 1.0F}
                                             : NE::Color{0.55F, 0.55F, 0.60F, 1.0F};
            } else if (group == "pickup") {
                fill = {1.0F, 0.78F, 0.18F, 0.85F};
                outline = {1.0F, 0.95F, 0.55F, 1.0F};
            } else if (group == "hazard") {
                fill = {0.85F, 0.18F, 0.18F, 0.35F};
                outline = {1.0F, 0.35F, 0.30F, 1.0F};
            } else if (group == "player") {
                fill = state.hitFlash > 0 ? NE::Color{0.95F, 0.25F, 0.20F, 1.0F}
                                          : NE::Color{0.25F, 0.85F, 0.55F, 1.0F};
                outline = {0.75F, 1.0F, 0.85F, 1.0F};
            } else if (group == "legacy") {
                fill = {0.25F, 0.65F, 0.95F, 0.55F};
                outline = {0.55F, 0.85F, 1.0F, 1.0F};
            }
            drawShape(drawing, object->collider().worldShape(object->transform()), fill, outline);
        }
    }

    static void drawHud(NE::Renderer2D& drawing, const NE::FrameInfo& frame, const Demo::World& world)
    {
        const Demo::State& state = world.state();
        drawing.drawDebugText("SCRIPTS: PLAYER, PICKUP, HAZARD, SCENE QUEST",
            NE::Vector2{18, 16}, TitleColor, 2);
        drawing.drawDebugText("SCORE " + std::to_string(state.score)
                + "   HP " + std::to_string(state.health)
                + "   PICKUPS " + std::to_string(state.collected) + "/" + std::to_string(state.totalPickups)
                + (state.exitUnlocked ? "   EXIT OPEN" : "   EXIT LOCKED"),
            NE::Vector2{18, 48}, TextColor, 2);
        drawing.drawDebugText("WASD / ARROWS - MOVE   SPACE - DASH   R - RESTART   ESC - EXIT",
            NE::Vector2{18, 78}, HintColor, 1);

        if (world.outcome() == Demo::Outcome::Playing) {
            return;
        }

        NE::DrawOptions overlay;
        overlay.color = {0.0F, 0.0F, 0.0F, 0.55F};
        drawing.drawRectangle(NE::Rect{0, 0, static_cast<float>(frame.window.width),
            static_cast<float>(frame.window.height)}, overlay);
        const char* result = world.outcome() == Demo::Outcome::Won ? "LEVEL COMPLETE" : "DEFEATED";
        const NE::Color color = world.outcome() == Demo::Outcome::Won
            ? NE::Color{0.45F, 1.0F, 0.65F, 1.0F}
            : NE::Color{1.0F, 0.45F, 0.40F, 1.0F};
        drawing.drawDebugText(result,
            NE::Vector2{static_cast<float>(frame.window.width) / 2.0F,
                static_cast<float>(frame.window.height) / 2.0F - 20.0F},
            color, 4, NE::TextAlignment::Center);
        drawing.drawDebugText("R - RESTART   ESC - EXIT",
            NE::Vector2{static_cast<float>(frame.window.width) / 2.0F,
                static_cast<float>(frame.window.height) / 2.0F + 36.0F},
            TextColor, 2, NE::TextAlignment::Center);
    }

    Demo::World world;
};
}

int NeuexpEngine::applicationMain()
{
    ScriptsApplication application;
    NE::ApplicationOptions options;
    options.window.width = WindowWidth;
    options.window.height = WindowHeight;
    options.window.minimumWidth = 640;
    options.window.minimumHeight = 480;
    options.window.resizable = true;
    options.window.title = WindowTitle;
    options.targetFramesPerSecond = 100;
    options.fixedStepTime = 1.0F / 60.0F;
    options.maxFixedSteps = 5;
    options.maxDeltaTime = 5.0F / 60.0F;

    Platform::Error error;
    if (!application.run(options, error)) {
        Platform::reportError(error);
        return 1;
    }
    return 0;
}
