#include "game.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <string>
#include <utility>

namespace Vitrage
{
namespace NE = NeuexpEngine;

namespace
{
constexpr char ErrorTitle[] = "VITRAGE";
constexpr NE::Color ClearColor{Theme::PaperShade};
}

Game::Game(Profile loadedProfile, std::filesystem::path loadedProfilePath, std::string loadedProblem,
    bool loadedProfileWritable)
    : profile(std::move(loadedProfile))
    , profilePath(std::move(loadedProfilePath))
    , startupProblem(std::move(loadedProblem))
    , profileWritable(loadedProfileWritable)
{
    camera.referenceSize = NE::Size2{ReferenceWidth, ReferenceHeight};
    camera.mode = NE::ViewportMode::Fit;
    camera.position = NE::Vector2{ReferenceWidth * 0.5F, ReferenceHeight * 0.5F};
}

bool Game::onStart(Platform::Error& error)
{
    if (!initializeRenderer(error)) {
        return false;
    }
    if (!loadResources(error)) {
        return false;
    }

    if (!startupProblem.empty()) {
        std::cerr << startupProblem << '\n';
    }

    bool supported = false;
    Platform::Error queryError;
    if (!queryVSyncSupport(supported, queryError)) {
        std::cerr << queryError.message << '\n';
    }
    vsyncAvailable = supported;
    std::string vsyncError;
    if (!applyVSync(profile.settings.vsync, vsyncError)) {
        std::cerr << vsyncError << '\n';
        profile.settings.vsync = false;
        vsyncAvailable = false;
    }

    applyTextureFiltering(profile.settings.textureFiltering);
    arena = std::make_unique<Arena>(assets);
    menu = std::make_unique<Menu>(assets, localization, profile, vsyncAvailable,
        profileWritable, makeCallbacks());
    menu->build();
    menu->showMain();
    mode = Mode::Menu;
    ready = true;
    return true;
}

bool Game::loadResources(Platform::Error& error)
{
    NE::ResourceFiles files;
    NE::ResourceError failure;
    if (!files.initialize(failure)) {
        error = Platform::Error{ErrorTitle, failure.message, {}};
        return false;
    }
    if (!assets.load(renderer(), files, failure) || !levels.load(files, failure)
        || !audio.load(files, failure)) {
        error = Platform::Error{ErrorTitle, failure.message, {}};
        return false;
    }

    std::filesystem::path languagePath;
    if (!files.resolve("lang/vitrage.lang", languagePath, failure)) {
        error = Platform::Error{ErrorTitle, failure.message, {}};
        return false;
    }
    NE::StorageError storageError;
    if (!localization.load(languagePath, storageError)) {
        error = Platform::Error{ErrorTitle, storageError.message, {}};
        return false;
    }
    if (!localization.hasLanguage("ru") || !localization.hasLanguage("en")) {
        error = Platform::Error{ErrorTitle, "The localization table must contain ru and en.", {}};
        return false;
    }
    if (localization.keys("ru") != localization.keys("en")) {
        error = Platform::Error{ErrorTitle, "The ru and en localization tables have different keys.", {}};
        return false;
    }
    localization.setFallbackLanguage("en");
    const std::string wanted = profile.settings.language;
    if (!localization.setLanguage(wanted)) {
        localization.setLanguage("en");
        profile.settings.language = "en";
        std::cerr << "Language '" << wanted << "' is not available; using 'en'." << '\n';
    }
    audio.setVolume(profile.settings.soundVolume);
    return true;
}

bool Game::applyVSync(bool enabled, std::string& error)
{
    if (enabled && !vsyncAvailable) {
        error = localization.text("settings.vsyncUnavailable");
        return false;
    }
    const NE::FrameRateMode target = enabled ? NE::FrameRateMode::VSync : NE::FrameRateMode::Limit;
    Platform::Error failure;
    if (!setFrameRateMode(target, failure)) {
        error = failure.message;
        return false;
    }
    if (enabled && frameRateMode() != NE::FrameRateMode::VSync) {
        error = localization.text("settings.vsyncUnavailable");
        return false;
    }
    return true;
}

bool Game::persistProfile(const Profile& candidate, std::string& error)
{
    if (!profileWritable || profilePath.empty()) {
        error = localization.text("menu.saveUnavailable");
        return false;
    }
    return saveProfile(profilePath, candidate, error);
}

MenuCallbacks Game::makeCallbacks()
{
    MenuCallbacks callbacks;
    callbacks.startCampaign = [this] {
        startLevelFromMenu(profile.progress.completedAll ? 1 : profile.progress.unlockedLevel);
    };
    callbacks.startLevel = [this](int level) { startLevelFromMenu(level); };
    callbacks.resumeGame = [this] { resumeGame(); };
    callbacks.restartLevel = [this] { restartCurrentLevel(); };
    callbacks.nextLevel = [this] { startNextLevel(); };
    callbacks.retryLevel = [this] { restartCurrentLevel(); };
    callbacks.toMainMenu = [this] { goToMainMenu(); };
    callbacks.exitApplication = [this] { requestExit(); };
    callbacks.applySettings = [this](const Settings& settings, std::string& error) {
        return applySettings(settings, error);
    };
    callbacks.previewLanguage = [this](const std::string& code, std::string& error) {
        return previewLanguage(code, error);
    };
    callbacks.previewVolume = [this](int percent) { audio.setVolume(percent); };
    callbacks.previewTextureFiltering = [this](bool enabled) { applyTextureFiltering(enabled); };
    callbacks.showMessage = [](const std::string& text) { std::cerr << text << '\n'; };
    callbacks.uiClick = [this] { audio.play(SoundId::UiClick); };
    return callbacks;
}

bool Game::applySettings(const Settings& settings, std::string& error)
{
    Profile candidate = profile;
    candidate.settings = settings;
    const bool vsyncChanged = settings.vsync != profile.settings.vsync;
    bool saved = false;
    if (previewLanguage(settings.language, error) && (!vsyncChanged || applyVSync(settings.vsync, error))) {
        saved = persistProfile(candidate, error);
        if (saved) {
            profile.settings = std::move(candidate.settings);
        } else if (vsyncChanged) {
            std::string rollbackError;
            if (!applyVSync(profile.settings.vsync, rollbackError)) {
                error += " / " + rollbackError;
            }
        }
    }
    // При неудаче профиль не менялся: возвращаем предпросмотр к сохранённым значениям.
    if (!saved && !localization.setLanguage(profile.settings.language)) {
        error += " / Cannot restore the interface language.";
    }
    audio.setVolume(profile.settings.soundVolume);
    applyTextureFiltering(profile.settings.textureFiltering);
    return saved;
}

void Game::applyTextureFiltering(bool enabled)
{
    const NE::TextureFilter filter = enabled ? NE::TextureFilter::Linear : NE::TextureFilter::Nearest;
    overlay.setTextFilter(filter);
    for (BlockVisual& block : assets.blocks) {
        for (NE::Sprite& frame : block.frames) {
            frame.filter = filter;
        }
    }
    for (NE::Animation& upgrade : assets.upgrades) {
        upgrade.filter = filter;
    }
    if (arena) {
        arena->setTextureFilter(filter);
    }
}

bool Game::previewLanguage(const std::string& code, std::string& error)
{
    if (!localization.setLanguage(code)) {
        error = "The selected language is not available.";
        return false;
    }
    return true;
}

bool Game::updateViews(const NE::FrameInfo& frame, Platform::Error& error)
{
    if (hudView.viewport.width == frame.window.width && hudView.viewport.height == frame.window.height) {
        return true;
    }
    const NE::Viewport viewport{0, 0, frame.window.width, frame.window.height};
    NE::CameraError cameraError = NE::CameraError::None;
    if (!camera.createView(viewport, baseView, cameraError)) {
        error = Platform::Error{ErrorTitle, "Cannot configure the game camera.", {}};
        return false;
    }
    // Масштаб UI берётся из фактического масштаба камеры. В режиме Fit он может
    // чуть отличаться от min(ширина/1280, высота/720) из-за целочисленного
    // viewport; общий масштаб держит мир, HUD и меню в одной системе координат.
    NE::UiCanvas canvas;
    canvas.scale = std::max(0.25F, baseView.worldToScreenTransform.m00);
    NE::UiError uiError = NE::UiError::None;
    if (!canvas.createView(viewport, hudView, uiError)) {
        error = Platform::Error{ErrorTitle, "Cannot configure the game HUD.", {}};
        return false;
    }
    if (!menu->setViewport(viewport, canvas.scale)) {
        error = Platform::Error{ErrorTitle, "Cannot configure the menu viewport.", {}};
        return false;
    }
    return true;
}

bool Game::onInput(const NE::FrameInfo& frame, Platform::Error& error)
{
    if (frame.window.minimized || frame.window.width <= 0 || frame.window.height <= 0) {
        pauseGame();
        return true;
    }
    if (!updateViews(frame, error)) {
        return false;
    }
    const NE::InputState& input = Platform::input();
    for (const NE::Event& event : input.events()) {
        if (mode == Mode::Playing) {
            if (event.type == NE::EventType::FocusLost) {
                pauseGame();
                continue;
            }
            if (event.type == NE::EventType::KeyPressed && event.key == NE::Key::Escape && !event.repeat) {
                pauseGame();
                continue;
            }
            if (event.type == NE::EventType::MouseMoved) {
                NE::Vector2 worldPoint;
                if (baseView.screenToWorld(NE::Vector2{static_cast<float>(event.x),
                        static_cast<float>(event.y)}, worldPoint)) {
                    arena->setPointerTarget(worldPoint.x, true);
                } else {
                    arena->setPointerTarget(0, false);
                }
            } else if (event.type == NE::EventType::MousePressed
                && event.button == NE::MouseButton::Left) {
                arena->requestLaunch();
            } else if (event.type == NE::EventType::KeyPressed && !event.repeat
                && (event.key == NE::Key::Space || event.key == NE::Key::Enter)) {
                arena->requestLaunch();
            }
        } else {
            menu->handle(event);
        }
    }
    if (mode == Mode::Playing) {
        float axis = 0;
        if (input.key(NE::Key::A).down || input.key(NE::Key::ArrowLeft).down) {
            axis -= 1;
        }
        if (input.key(NE::Key::D).down || input.key(NE::Key::ArrowRight).down) {
            axis += 1;
        }
        arena->setKeyboardAxis(axis);
    }
    return true;
}

bool Game::onUpdate(const NE::FrameInfo& frame, Platform::Error&)
{
    if (mode != Mode::Playing) {
        return true;
    }
    arena->update(frame.deltaTime);
    for (SoundId sound : arena->takeSounds()) {
        audio.play(sound);
    }
    const LevelOutcome result = arena->outcome();
    if (result == LevelOutcome::Cleared) {
        finishLevelCleared();
    } else if (result == LevelOutcome::Lost) {
        finishLevelLost();
    }
    return true;
}

bool Game::onPrepareFrame(const NE::FrameInfo&, Platform::Error&)
{
    audio.update();
    return true;
}

void Game::startLevelFromMenu(int level)
{
    beginLevel(level, StartingLives, 0);
}

void Game::beginLevel(int level, int lives, int score)
{
    const LevelData* data = levels.find(level);
    if (data == nullptr) {
        std::cerr << "Cannot find level " << level << ".\n";
        return;
    }
    currentLevel = level;
    levelStartLives = lives;
    levelStartScore = score;
    ++runCounter;
    const std::uint32_t seed = static_cast<std::uint32_t>(level) * 7919U
        + runCounter * 104729U;
    arena->startLevel(*data, lives, score, seed);
    mode = Mode::Playing;
    setPaused(false);
}

void Game::restartCurrentLevel()
{
    if (mode != Mode::Paused && mode != Mode::GameOver) {
        return;
    }
    beginLevel(currentLevel, levelStartLives, levelStartScore);
}

void Game::startNextLevel()
{
    if (mode != Mode::LevelClear || currentLevel >= LevelCount) {
        return;
    }
    const int carriedLives = std::max(1, arena->lives());
    const int carriedScore = arena->score();
    beginLevel(currentLevel + 1, carriedLives, carriedScore);
}

void Game::goToMainMenu()
{
    mode = Mode::Menu;
    setPaused(false);
    menu->showMain();
}

void Game::pauseGame()
{
    if (mode != Mode::Playing) {
        return;
    }
    mode = Mode::Paused;
    setPaused(true);
    menu->showPause(levelNameKey(currentLevel));
}

void Game::resumeGame()
{
    if (mode != Mode::Paused) {
        return;
    }
    mode = Mode::Playing;
    setPaused(false);
}

void Game::finishLevelCleared()
{
    if (mode != Mode::Playing) {
        return;
    }
    const int levelNumber = currentLevel;
    const int levelScore = arena->levelScore();
    const int clearBonus = arena->clearBonus();
    int& best = profile.progress.bestScores[static_cast<std::size_t>(levelNumber - 1)];
    const bool newRecord = levelScore > best;
    best = std::max(best, levelScore);
    profile.progress.unlockedLevel = std::max(profile.progress.unlockedLevel,
        std::min(LevelCount, levelNumber + 1));
    if (levelNumber == LevelCount) {
        profile.progress.completedAll = true;
    }

    std::string saveError;
    const bool saved = persistProfile(profile, saveError);
    if (!saved) {
        std::cerr << saveError << '\n';
    }

    LevelResultView view;
    view.levelScore = levelScore;
    view.clearBonus = clearBonus;
    view.bestScore = best;
    view.newRecord = newRecord;
    view.campaignComplete = levelNumber == LevelCount;
    view.saveFailed = !saved;

    menu->showLevelClear(view, levelNameKey(levelNumber));
    mode = Mode::LevelClear;
    setPaused(true);
    audio.play(levelNumber == LevelCount ? SoundId::Victory : SoundId::LevelClear);
}

void Game::finishLevelLost()
{
    if (mode != Mode::Playing) {
        return;
    }
    LevelResultView view;
    view.levelScore = arena->levelScore();
    view.bestScore = profile.progress.bestScores[static_cast<std::size_t>(currentLevel - 1)];
    menu->showGameOver(view, levelNameKey(currentLevel));
    mode = Mode::GameOver;
    setPaused(true);
    audio.play(SoundId::LevelFail);
}

bool Game::onRender(const NE::FrameInfo& frame, Platform::Error& error)
{
    if (frame.window.minimized || frame.window.width <= 0 || frame.window.height <= 0) {
        return true;
    }
    const float realTime = static_cast<float>(frame.realTime);
    beginFrame(frame.window.width, frame.window.height, ClearColor);
    NE::Renderer2D& renderer = this->renderer();
    NE::ResourceError failure;
    bool drawn = true;

    if (mode == Mode::Menu) {
        renderer.setWorldView(baseView);
        drawn = overlay.drawMenuBackground(renderer, realTime, failure);
        if (drawn && menu->needsDim()) {
            overlay.drawShade(renderer, 0.42F);
        }
        if (drawn) {
            drawn = menu->draw(renderer, failure);
        }
    } else {
        const float trauma = arena->shakeTrauma();
        if (mode == Mode::Playing && profile.settings.screenShake && trauma > 0) {
            NE::Camera2 cameraForFrame = camera;
            const float strength = trauma * trauma * 11.0F;
            cameraForFrame.position.x += std::sin(realTime * 47.0F) * strength;
            cameraForFrame.position.y += std::cos(realTime * 59.0F) * strength * 0.72F;
            NE::CameraView renderView;
            NE::CameraError cameraError = NE::CameraError::None;
            if (!cameraForFrame.createView(hudView.viewport, renderView, cameraError)) {
                Platform::Error frameError;
                endFrame(frameError);
                error = Platform::Error{ErrorTitle, "Cannot configure the game view.", {}};
                return false;
            }
            renderer.setWorldView(renderView);
        } else {
            renderer.setWorldView(baseView);
        }
        NE::DrawOptions background;
        background.layer = -20;
        renderer.drawTexture(assets.backdrop, NE::Rect{-24, -16, ReferenceWidth + 48, ReferenceHeight + 32},
            background);
        arena->draw(renderer);
        const int best = profile.progress.bestScores[static_cast<std::size_t>(currentLevel - 1)];
        drawn = overlay.drawHud(renderer, *arena, best, mode == Mode::Playing, realTime, failure);
        if (drawn && mode != Mode::Playing) {
            overlay.drawShade(renderer, 0.52F);
            drawn = menu->draw(renderer, failure);
        }
    }

    const bool finished = endFrame(error);
    if (!drawn) {
        error = Platform::Error{ErrorTitle, failure.message, {}};
    }
    return drawn && finished;
}

bool Game::onStop(Platform::Error& error)
{
    audio.shutdown();
    if (ready && profileWritable && !profilePath.empty()) {
        std::string saveError;
        if (!persistProfile(profile, saveError)) {
            error = Platform::Error{ErrorTitle, saveError, {}};
            return false;
        }
    }
    return true;
}
}
