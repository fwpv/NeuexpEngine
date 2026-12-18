#pragma once

#include "app/application.h"
#include "app/platform.h"
#include "arena.h"
#include "audio.h"
#include "core/camera.h"
#include "graphics/ui_view.h"
#include "level.h"
#include "localization/localization.h"
#include "menu.h"
#include "profile.h"
#include "resources.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace Vitrage
{
class Game final : public NeuexpEngine::Application
{
public:
    Game(Profile profile, std::filesystem::path profilePath, std::string startupProblem,
        bool profileWritable);

private:
    enum class Mode
    {
        Menu,
        Playing,
        Paused,
        LevelClear,
        GameOver
    };

    bool onStart(Platform::Error& error) override;
    bool onInput(const NeuexpEngine::FrameInfo& frame, Platform::Error& error) override;
    bool onUpdate(const NeuexpEngine::FrameInfo& frame, Platform::Error& error) override;
    bool onPrepareFrame(const NeuexpEngine::FrameInfo& frame, Platform::Error& error) override;
    bool onRender(const NeuexpEngine::FrameInfo& frame, Platform::Error& error) override;
    bool onStop(Platform::Error& error) override;

    bool loadResources(Platform::Error& error);
    bool updateViews(const NeuexpEngine::FrameInfo& frame, Platform::Error& error);
    bool applyVSync(bool enabled, std::string& error);
    bool persistProfile(Profile& candidate, std::string& error);
    MenuCallbacks makeCallbacks();
    bool applySettings(const Settings& settings, std::string& error);
    bool previewLanguage(const std::string& code, std::string& error);
    void applyTextureFiltering(bool enabled);

    void startLevelFromMenu(int level);
    void beginLevel(int level, int lives, int score);
    void restartCurrentLevel();
    void startNextLevel();
    void goToMainMenu();
    void pauseGame();
    void resumeGame();
    void finishLevelCleared();
    void finishLevelLost();

    bool drawMenuWorld(NeuexpEngine::Renderer2D& renderer, NeuexpEngine::ResourceError& error);
    bool drawHud(NeuexpEngine::Renderer2D& renderer, NeuexpEngine::ResourceError& error);
    bool drawText(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::BitmapFont& font,
        std::string_view text, NeuexpEngine::Vector2 position, float scale, NeuexpEngine::Color color,
        NeuexpEngine::TextAlignment alignment, float wrapWidth, int layer, float order,
        NeuexpEngine::ResourceError& error, float lineSpacing = 0);
    void drawShade(NeuexpEngine::Renderer2D& renderer, float alpha);

    Profile profile;
    std::filesystem::path profilePath;
    std::string startupProblem;
    bool profileWritable = true;
    bool ready = false;

    Assets assets;
    NeuexpEngine::Localization localization;
    Audio audio;
    LevelSet levels;
    std::unique_ptr<Arena> arena;
    std::unique_ptr<Menu> menu;

    Mode mode = Mode::Menu;
    int currentLevel = 1;
    int levelStartLives = StartingLives;
    int levelStartScore = 0;
    std::uint32_t runCounter = 0;
    bool vsyncAvailable = false;
    bool textureFilteringEnabled = false;
    double realTime = 0;

    NeuexpEngine::Camera2 camera;
    NeuexpEngine::CameraView baseView;
    NeuexpEngine::UiView hudView;
    float uiScale = 1;
};
}
