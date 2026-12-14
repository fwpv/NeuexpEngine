#include "game.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Vitrage
{
namespace NE = NeuexpEngine;

namespace
{
constexpr char ErrorTitle[] = "VITRAGE";
constexpr NE::Color ClearColor{0.012F, 0.018F, 0.042F, 1};
constexpr NE::Color TextMain{0.92F, 0.96F, 1.0F, 1};
constexpr NE::Color TextSoft{0.58F, 0.73F, 0.86F, 1};
constexpr NE::Color Accent{0.64F, 0.94F, 1.0F, 1};
constexpr NE::Color Warm{1.0F, 0.82F, 0.48F, 1};
constexpr float HudPanelWidth = 192;
constexpr float HudPanelTop = 90;
constexpr float HudPanelHeight = 600;
constexpr std::array<UpgradeKind, 4> TimedUpgrades{
    UpgradeKind::Wide, UpgradeKind::Laser, UpgradeKind::Slow, UpgradeKind::Shield};

std::string twoDigits(int value)
{
    return (value < 10 ? "0" : "") + std::to_string(value);
}

const char* upgradeNameKey(UpgradeKind kind)
{
    switch (kind) {
    case UpgradeKind::Wide:
        return "powerup.wide";
    case UpgradeKind::Laser:
        return "powerup.laser";
    case UpgradeKind::Multiball:
        return "powerup.multiball";
    case UpgradeKind::Slow:
        return "powerup.slow";
    case UpgradeKind::Shield:
        return "powerup.shield";
    case UpgradeKind::Life:
        return "powerup.life";
    case UpgradeKind::Count:
        break;
    }
    return "powerup.wide";
}

NE::Color upgradeTint(UpgradeKind kind)
{
    switch (kind) {
    case UpgradeKind::Wide:
        return {0.34F, 0.90F, 1.0F, 1};
    case UpgradeKind::Laser:
        return {1.0F, 0.40F, 0.88F, 1};
    case UpgradeKind::Multiball:
        return {1.0F, 0.82F, 0.38F, 1};
    case UpgradeKind::Slow:
        return {0.56F, 0.70F, 1.0F, 1};
    case UpgradeKind::Shield:
        return {0.40F, 1.0F, 0.78F, 1};
    case UpgradeKind::Life:
        return {1.0F, 0.50F, 0.62F, 1};
    case UpgradeKind::Count:
        break;
    }
    return {1, 1, 1, 1};
}

bool drawText(NE::Renderer2D& renderer, const NE::BitmapFont& font, std::string_view text,
    NE::Vector2 position, float scale, NE::Color color, NE::TextAlignment alignment,
    float wrapWidth, int layer, float order, NE::ResourceError& error, float lineSpacing = 0)
{
    NE::TextLayoutOptions options;
    options.width = wrapWidth;
    options.scale = scale;
    options.lineSpacing = lineSpacing;
    options.alignment = alignment;
    NE::TextLayout layout;
    if (!layout.build(font, text, error, options)) {
        return false;
    }
    NE::DrawOptions draw;
    draw.color = color;
    draw.layer = layer;
    draw.order = order;
    // Растровые шрифты при дробном масштабе UI должны оставаться чёткими:
    // линейная фильтрация размывает глифы, поэтому используем ближайший пиксель.
    renderer.drawText(layout, position, draw, NE::TextureFilter::Nearest);
    return true;
}

void drawSpriteInRect(NE::Renderer2D& renderer, NE::Sprite sprite, const NE::Rect& bounds, NE::Color tint,
    int layer, float order)
{
    sprite.size = bounds.size;
    sprite.transform.position = bounds.position;
    sprite.transform.origin = NE::Vector2{};
    sprite.transform.rotation = 0;
    sprite.transform.scale = NE::Vector2{1, 1};
    sprite.color = tint;
    NE::DrawOptions options;
    options.layer = layer;
    options.order = order;
    renderer.drawSprite(sprite, options);
}

void drawPanel(NE::Renderer2D& renderer, float x, float y, float width, float height, int layer)
{
    NE::DrawOptions options;
    options.layer = layer;
    renderer.drawGradientRectangle(NE::Rect{x, y, width, height},
        NE::Color{0.042F, 0.070F, 0.125F, 0.90F}, NE::Color{0.020F, 0.028F, 0.060F, 0.92F}, options);
    options.color = NE::Color{0.30F, 0.68F, 0.85F, 0.44F};
    options.order = 1;
    renderer.drawRectangle(NE::Rect{x, y, width, 1}, options);
    renderer.drawRectangle(NE::Rect{x, y + height - 1, width, 1}, options);
    renderer.drawRectangle(NE::Rect{x, y, 1, height}, options);
    renderer.drawRectangle(NE::Rect{x + width - 1, y, 1, height}, options);
    options.color = NE::Color{0.58F, 0.93F, 1.0F, 0.86F};
    options.order = 2;
    renderer.drawRectangle(NE::Rect{x + 10, y + 6, 28, 2}, options);
    renderer.drawRectangle(NE::Rect{x + width - 38, y + height - 8, 28, 2}, options);
}

void drawSeparator(NE::Renderer2D& renderer, float x, float y, float width, int layer)
{
    NE::DrawOptions options;
    options.color = NE::Color{0.44F, 0.72F, 0.90F, 0.22F};
    options.layer = layer;
    options.order = 3;
    renderer.drawRectangle(NE::Rect{x, y, width, 1}, options);
}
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

    arena = std::make_unique<Arena>(assets);
    menu = std::make_unique<Menu>(assets, localization, profile.settings, vsyncAvailable,
        profileWritable, makeCallbacks());
    menu->build();
    menu->setProgress(profile.progress);
    menu->setProfileWritable(profileWritable);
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
    if (!assets.load(getRenderer(), files, failure) || !levels.load(files, failure)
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

bool Game::persistProfile(Profile& candidate, std::string& error)
{
    if (!profileWritable || profilePath.empty()) {
        return true;
    }
    Platform::WindowState state;
    Platform::Error stateError;
    if (!Platform::getWindowState(state, stateError)) {
        std::cerr << stateError.message << '\n';
    } else if (!state.minimized && state.width >= MinimumWindowWidth && state.height >= MinimumWindowHeight) {
        candidate.windowWidth = state.width;
        candidate.windowHeight = state.height;
    }
    if (!saveProfile(profilePath, candidate, error)) {
        return false;
    }
    return true;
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
    callbacks.showMessage = [](const std::string& text) { std::cerr << text << '\n'; };
    callbacks.uiClick = [this] { audio.play(SoundId::UiClick); };
    return callbacks;
}

bool Game::applySettings(const Settings& settings, std::string& error)
{
    if (settings.language != localization.language()
        && !localization.setLanguage(settings.language)) {
        error = "The selected language is not available.";
        return false;
    }
    if (settings.vsync && !vsyncAvailable) {
        error = localization.text("settings.vsyncUnavailable");
        return false;
    }
    const bool vsyncChanged = settings.vsync != profile.settings.vsync;
    if (vsyncChanged && !applyVSync(settings.vsync, error)) {
        return false;
    }
    Profile candidate = profile;
    candidate.settings = settings;
    if (!persistProfile(candidate, error)) {
        if (vsyncChanged) {
            std::string rollbackError;
            if (!applyVSync(profile.settings.vsync, rollbackError)) {
                error += " / " + rollbackError;
            }
        }
        return false;
    }
    profile = std::move(candidate);
    audio.setVolume(profile.settings.soundVolume);
    menu->setAppliedSettings(profile.settings);
    return true;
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
    if (frame.window.minimized || frame.window.width <= 0 || frame.window.height <= 0) {
        return true;
    }
    const NE::Viewport viewport{0, 0, frame.window.width, frame.window.height};
    camera.position = NE::Vector2{ReferenceWidth * 0.5F, ReferenceHeight * 0.5F};
    camera.zoom = 1;
    camera.referenceSize = NE::Size2{ReferenceWidth, ReferenceHeight};
    camera.mode = NE::ViewportMode::Fit;
    NE::CameraError cameraError = NE::CameraError::None;
    if (!camera.createView(viewport, baseView, cameraError)) {
        error = Platform::Error{ErrorTitle, "Cannot configure the game camera.", {}};
        return false;
    }
    // Масштаб UI берётся из фактического масштаба камеры. В режиме Fit он может
    // чуть отличаться от min(ширина/1280, высота/720) из-за целочисленного
    // viewport; общий масштаб нужен, чтобы пиксели шрифтов оставались целыми
    // и одновременно совпадали у мира, HUD и меню.
    uiScale = std::max(0.25F, baseView.worldToScreenTransform.m00);
    NE::UiCanvas canvas;
    canvas.scale = uiScale;
    NE::UiError uiError = NE::UiError::None;
    if (!canvas.createView(viewport, hudView, uiError)) {
        error = Platform::Error{ErrorTitle, "Cannot configure the game HUD.", {}};
        return false;
    }
    if (!menu->setViewport(viewport, uiScale)) {
        error = Platform::Error{ErrorTitle, "Cannot configure the menu viewport.", {}};
        return false;
    }
    return true;
}

bool Game::onInput(const NE::FrameInfo& frame, Platform::Error& error)
{
    realTime = frame.realTime;
    if (frame.window.minimized || frame.window.width <= 0 || frame.window.height <= 0) {
        return true;
    }
    if (!updateViews(frame, error)) {
        return false;
    }
    const NE::InputState& input = Platform::getInput();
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

bool Game::onPrepareFrame(const NE::FrameInfo& frame, Platform::Error& error)
{
    if (frame.window.minimized) {
        return true;
    }
    if (!updateViews(frame, error)) {
        return false;
    }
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
    beginLevel(currentLevel, StartingLives, levelStartScore);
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
    menu->setProgress(profile.progress);
    menu->showMain();
}

void Game::pauseGame()
{
    if (mode != Mode::Playing) {
        return;
    }
    mode = Mode::Paused;
    setPaused(true);
    menu->showPause(localization.text(levelNameKey(currentLevel)));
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

    Profile candidate = profile;
    std::string saveError;
    if (!persistProfile(candidate, saveError)) {
        std::cerr << saveError << '\n';
    } else {
        profile = std::move(candidate);
    }

    LevelResultView view;
    view.levelNumber = levelNumber;
    view.levelScore = levelScore;
    view.clearBonus = clearBonus;
    view.bestScore = best;
    view.newRecord = newRecord;
    view.campaignComplete = levelNumber == LevelCount;

    menu->setProgress(profile.progress);
    menu->showLevelClear(view, localization.text(levelNameKey(levelNumber)));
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
    view.levelNumber = currentLevel;
    view.levelScore = arena->levelScore();
    view.bestScore = profile.progress.bestScores[static_cast<std::size_t>(currentLevel - 1)];
    menu->setProgress(profile.progress);
    menu->showGameOver(view, localization.text(levelNameKey(currentLevel)));
    mode = Mode::GameOver;
    setPaused(true);
    audio.play(SoundId::LevelFail);
}

bool Game::drawMenuWorld(NE::Renderer2D& renderer, NE::ResourceError& error)
{
    NE::DrawOptions background;
    background.layer = -20;
    renderer.drawTexture(assets.backdrop, NE::Rect{0, 0, ReferenceWidth, ReferenceHeight}, background);

    // Медленно плывущие кристаллы поддерживают атмосферу, не мешая чтению меню.
    struct FloatingBlock
    {
        BlockKind kind;
        NE::Vector2 position;
        float scale;
        float rotation;
        float alpha;
    };
    const std::array<FloatingBlock, 5> floating{{
        {BlockKind::Crystal, {548, 530}, 2.15F, -0.20F, 0.83F},
        {BlockKind::Hard, {690, 596}, 1.45F, 0.34F, 0.68F},
        {BlockKind::Gift, {156, 604}, 1.50F, 0.12F, 0.65F},
        {BlockKind::Core, {404, 636}, 1.25F, -0.42F, 0.62F},
        {BlockKind::Explosive, {688, 472}, 0.92F, 0.50F, 0.68F},
    }};
    for (std::size_t index = 0; index < floating.size(); ++index) {
        const FloatingBlock& item = floating[index];
        const BlockVisual& art = assets.blocks[blockVisualIndex(item.kind)];
        NE::Sprite sprite = art.frames[0];
        sprite.size = NE::Size2{BlockWidth * item.scale, BlockHeight * item.scale};
        sprite.transform.origin = NE::Vector2{sprite.size.width * 0.5F, sprite.size.height * 0.5F};
        sprite.transform.position = item.position + NE::Vector2{0,
            std::sin(static_cast<float>(realTime) * 0.55F + static_cast<float>(index) * 1.7F) * 5.0F};
        sprite.transform.rotation = item.rotation
            + std::sin(static_cast<float>(realTime) * 0.30F + static_cast<float>(index)) * 0.045F;
        sprite.color = NE::Color{1, 1, 1, item.alpha};
        NE::DrawOptions spriteOptions;
        spriteOptions.layer = -12;
        renderer.drawSprite(sprite, spriteOptions);
    }

    // Каждый шрифт заголовка масштабируется целым числом пикселей растра,
    // поэтому блок собирается по фактическим высотам строк, а не по фиксированным Y.
    const float viewScale = std::max(0.25F, uiScale);
    auto scaledFont = [viewScale](float desired, int minimum) {
        const int pixels = std::max(minimum, static_cast<int>(std::lround(desired * viewScale)));
        return static_cast<float>(pixels) / viewScale;
    };
    const float kickerScale = scaledFont(0.86F, 1);
    const float titleScale = scaledFont(1.95F, 2);
    const float taglineScale = scaledFont(0.92F, 1);
    const float descriptionScale = scaledFont(0.92F, 1);
    float cursorY = 176.0F;

    if (!drawText(renderer, assets.bodyFont, localization.text("menu.kicker"), NE::Vector2{116, cursorY},
            kickerScale, NE::Color{0.64F, 0.94F, 1.0F, 0.92F}, NE::TextAlignment::Left, 0, -4, 0, error)) {
        return false;
    }
    cursorY += assets.bodyFont.lineHeight() * kickerScale + 8.0F;

    const std::string title = "VITRAGE";
    if (!drawText(renderer, assets.titleFont, title, NE::Vector2{116, cursorY + 4}, titleScale,
            NE::Color{0, 0, 0, 0.55F}, NE::TextAlignment::Left, 0, -6, 0, error)
        || !drawText(renderer, assets.titleFont, title, NE::Vector2{114, cursorY + 2}, titleScale,
            NE::Color{0.38F, 0.82F, 1.0F, 0.28F}, NE::TextAlignment::Left, 0, -5, 0, error)
        || !drawText(renderer, assets.titleFont, title, NE::Vector2{112, cursorY}, titleScale,
            NE::Color{0.97F, 0.99F, 1.0F, 1}, NE::TextAlignment::Left, 0, -4, 0, error)) {
        return false;
    }
    cursorY += assets.titleFont.lineHeight() * titleScale + 6.0F;

    if (!drawText(renderer, assets.titleFont, localization.text("menu.tagline"), NE::Vector2{116, cursorY},
            taglineScale, NE::Color{0.82F, 0.90F, 1.0F, 0.92F}, NE::TextAlignment::Left, 0, -4, 0, error)) {
        return false;
    }
    cursorY += assets.titleFont.lineHeight() * taglineScale + 8.0F;

    // Акцентная линия под заголовком.
    NE::DrawOptions line;
    line.color = NE::Color{0.50F, 0.92F, 1.0F, 0.82F};
    line.layer = -3;
    renderer.drawRectangle(NE::Rect{116, cursorY, 124, 2}, line);
    line.color = NE::Color{0.34F, 0.58F, 0.86F, 0.5F};
    renderer.drawRectangle(NE::Rect{248, cursorY, 58, 2}, line);
    for (int index = 0; index < 3; ++index) {
        const float cx = 330.0F + static_cast<float>(index) * 18.0F;
        const float size = 4.0F - static_cast<float>(index) * 0.7F;
        NE::Polygon diamond{
            NE::Vector2{cx, cursorY + 1 - size}, NE::Vector2{cx + size, cursorY + 1},
            NE::Vector2{cx, cursorY + 1 + size}, NE::Vector2{cx - size, cursorY + 1},
        };
        NE::DrawOptions diamondOptions;
        diamondOptions.color = NE::Color{0.64F, 0.94F, 1.0F, 0.80F - static_cast<float>(index) * 0.2F};
        diamondOptions.layer = -3;
        renderer.drawPolygon(diamond, diamondOptions);
    }
    cursorY += 12.0F;

    if (!drawText(renderer, assets.bodyFont, localization.text("menu.description"), NE::Vector2{116, cursorY},
            descriptionScale, NE::Color{0.58F, 0.73F, 0.86F, 0.95F}, NE::TextAlignment::Left, 430, -4, 0, error)) {
        return false;
    }
    return true;
}

bool Game::drawHud(NE::Renderer2D& renderer, NE::ResourceError& error)
{
    if (!arena) {
        return true;
    }
    renderer.setUiView(hudView);
    const float originX = std::max(0.0F, (hudView.size.width - ReferenceWidth) * 0.5F);
    const float originY = std::max(0.0F, (hudView.size.height - ReferenceHeight) * 0.5F);
    auto at = [originX, originY](float x, float y) { return NE::Vector2{originX + x, originY + y}; };
    // Как и в меню, растр шрифта масштабируется только целым числом пикселей.
    // textScale переводит этот масштаб в логические единицы HUD.
    const float pixelScale = std::max(1.0F, std::floor(uiScale + 0.5F));
    const float textScale = pixelScale / uiScale;
    const float bodyHeight = assets.bodyFont.lineHeight() * textScale;

    drawPanel(renderer, originX + 28, originY + HudPanelTop, HudPanelWidth, HudPanelHeight, 0);
    drawPanel(renderer, originX + 1060, originY + HudPanelTop, HudPanelWidth, HudPanelHeight, 0);

    const LevelData& level = arena->level();
    const std::string levelNumber = twoDigits(level.number) + " / " + twoDigits(LevelCount);
    const std::string levelName = localization.text(levelNameKey(level.number));
    const std::string score = formatNumber(arena->score());

    if (!drawText(renderer, assets.bodyFont, "VITRAGE", at(40, 98), textScale, Accent,
            NE::TextAlignment::Left, 0, 2, 0, error)) {
        return false;
    }
    drawSeparator(renderer, originX + 40, originY + 128, 168, 1);
    if (!drawText(renderer, assets.bodyFont, localization.text("hud.level"), at(40, 136), textScale, TextSoft,
            NE::TextAlignment::Left, 0, 2, 0, error)
        || !drawText(renderer, assets.titleFont, levelNumber, at(40, 161), textScale, TextMain,
            NE::TextAlignment::Left, 0, 2, 0, error)
        || !drawText(renderer, assets.bodyFont, levelName, at(40, 214), textScale, Accent,
            NE::TextAlignment::Left, 166, 2, 0, error)) {
        return false;
    }
    drawSeparator(renderer, originX + 40, originY + 270, 168, 1);
    if (!drawText(renderer, assets.bodyFont, localization.text("hud.score"), at(40, 278), textScale, TextSoft,
            NE::TextAlignment::Left, 0, 2, 0, error)
        || !drawText(renderer, assets.titleFont, score, at(40, 303), textScale, Warm,
            NE::TextAlignment::Left, 0, 2, 0, error)) {
        return false;
    }
    if (arena->combo() > 0) {
        const std::string combo = localization.text("hud.combo") + " x" + std::to_string(arena->combo());
        if (!drawText(renderer, assets.bodyFont, combo, at(40, 357), textScale,
                arena->combo() > 1 ? Warm : TextSoft, NE::TextAlignment::Left, 0, 2, 0, error)) {
            return false;
        }
    }
    drawSeparator(renderer, originX + 40, originY + 389, 168, 1);
    if (!drawText(renderer, assets.bodyFont, localization.text("hud.lives"), at(40, 397), textScale, TextSoft,
            NE::TextAlignment::Left, 0, 2, 0, error)) {
        return false;
    }
    for (int index = 0; index < MaximumLives; ++index) {
        const float cx = originX + 48.0F + static_cast<float>(index) * 23.0F;
        const float cy = originY + 445.0F;
        const bool alive = index < arena->lives();
        const NE::Color color = alive ? NE::Color{0.58F, 0.95F, 1.0F, 0.95F}
            : NE::Color{0.30F, 0.42F, 0.58F, 0.32F};
        const NE::Polygon diamond{
            NE::Vector2{cx, cy - 7.5F}, NE::Vector2{cx + 6.0F, cy},
            NE::Vector2{cx, cy + 7.5F}, NE::Vector2{cx - 6.0F, cy},
        };
        NE::DrawOptions diamondOptions;
        diamondOptions.color = color;
        diamondOptions.layer = 2;
        if (alive) {
            renderer.drawPolygon(diamond, diamondOptions);
        } else {
            renderer.drawLine(NE::Vector2{cx, cy - 7.5F}, NE::Vector2{cx + 6.0F, cy}, diamondOptions);
            renderer.drawLine(NE::Vector2{cx + 6.0F, cy}, NE::Vector2{cx, cy + 7.5F}, diamondOptions);
            renderer.drawLine(NE::Vector2{cx, cy + 7.5F}, NE::Vector2{cx - 6.0F, cy}, diamondOptions);
            renderer.drawLine(NE::Vector2{cx - 6.0F, cy}, NE::Vector2{cx, cy - 7.5F}, diamondOptions);
        }
    }
    if (!drawText(renderer, assets.bodyFont, localization.text("hud.footer"), at(40, 646), textScale,
            NE::Color{0.46F, 0.60F, 0.76F, 0.85F}, NE::TextAlignment::Left, 176, 2, 0, error)) {
        return false;
    }

    if (!drawText(renderer, assets.bodyFont, localization.text("hud.effects"), at(1072, 98), textScale, Accent,
            NE::TextAlignment::Left, 0, 2, 0, error)) {
        return false;
    }
    drawSeparator(renderer, originX + 1072, originY + 128, 160, 1);
    for (std::size_t index = 0; index < TimedUpgrades.size(); ++index) {
        const UpgradeKind kind = TimedUpgrades[index];
        const float remaining = arena->effectRemaining(kind);
        const bool active = remaining > 0;
        const float rowY = 136.0F + static_cast<float>(index) * 62.0F;
        const NE::Color tint = upgradeTint(kind);
        const NE::Color iconColor = active ? NE::Color{1, 1, 1, 1} : NE::Color{0.55F, 0.65F, 0.76F, 0.38F};
        drawSpriteInRect(renderer, assets.upgrades[upgradeVisualIndex(kind)],
            NE::Rect{originX + 1072, originY + rowY, 24, 24}, iconColor, 2, 0);
        const NE::Color nameColor = active ? TextMain : NE::Color{0.52F, 0.64F, 0.78F, 0.5F};
        if (!drawText(renderer, assets.bodyFont, localization.text(upgradeNameKey(kind)),
                at(1102, rowY), textScale, nameColor, NE::TextAlignment::Left, 130, 2, 0, error)) {
            return false;
        }
        std::string remainingText;
        if (active) {
            remainingText = std::to_string(static_cast<int>(std::ceil(remaining))) + " "
                + localization.text("hud.seconds");
        } else {
            remainingText = "—";
        }
        const float secondLineY = rowY + bodyHeight + 4.0F;
        // Ширина нужна для выравнивания: при width = 0 TextLayout не сдвигает строку.
        if (!drawText(renderer, assets.bodyFont, remainingText, at(1182, secondLineY), textScale,
                active ? tint : NE::Color{0.52F, 0.64F, 0.78F, 0.5F}, NE::TextAlignment::Right,
                50, 2, 0, error)) {
            return false;
        }
        NE::DrawOptions bar;
        bar.layer = 2;
        bar.color = NE::Color{0.10F, 0.17F, 0.28F, 0.86F};
        const float barY = secondLineY + bodyHeight * 0.5F - 2.0F;
        renderer.drawRectangle(NE::Rect{originX + 1102, originY + barY, 74, 4}, bar);
        if (active) {
            const float maximum = upgradeDuration(kind);
            const float fraction = maximum > 0 ? std::clamp(remaining / maximum, 0.0F, 1.0F) : 0;
            bar.color = tint;
            renderer.drawRectangle(NE::Rect{originX + 1102, originY + barY, 74 * fraction, 4}, bar);
        }
    }

    drawSeparator(renderer, originX + 1072, originY + 392, 160, 1);
    if (!drawText(renderer, assets.bodyFont, localization.text("hud.progress"), at(1072, 400), textScale, TextSoft,
            NE::TextAlignment::Left, 0, 2, 0, error)) {
        return false;
    }
    {
        const int total = std::max(1, arena->blocksTotal());
        const int destroyed = total - arena->blocksRemaining();
        const float fraction = std::clamp(static_cast<float>(destroyed) / static_cast<float>(total), 0.0F, 1.0F);
        NE::DrawOptions bar;
        bar.layer = 2;
        bar.color = NE::Color{0.10F, 0.17F, 0.28F, 0.86F};
        renderer.drawRectangle(NE::Rect{originX + 1072, originY + 430, 160, 6}, bar);
        bar.color = NE::Color{0.44F, 0.90F, 1.0F, 0.92F};
        renderer.drawRectangle(NE::Rect{originX + 1072, originY + 430, 160 * fraction, 6}, bar);
    }
    if (!drawText(renderer, assets.bodyFont, localization.text("hud.blocks") + ": "
            + std::to_string(arena->blocksTotal() - arena->blocksRemaining()) + " / "
            + std::to_string(arena->blocksTotal()), at(1072, 442), textScale, TextSoft,
            NE::TextAlignment::Left, 160, 2, 0, error)) {
        return false;
    }
    const int best = currentLevel >= 1 && currentLevel <= LevelCount
        ? profile.progress.bestScores[static_cast<std::size_t>(currentLevel - 1)] : 0;
    if (!drawText(renderer, assets.bodyFont, localization.text("hud.best"), at(1072, 474), textScale, TextSoft,
            NE::TextAlignment::Left, 0, 2, 0, error)
        || !drawText(renderer, assets.titleFont, formatNumber(best), at(1072, 500), textScale, Warm,
            NE::TextAlignment::Left, 0, 2, 0, error)) {
        return false;
    }

    drawSeparator(renderer, originX + 1072, originY + 557, 160, 1);
    if (!drawText(renderer, assets.bodyFont, localization.text("hud.controls"), at(1072, 565), textScale, TextSoft,
            NE::TextAlignment::Left, 0, 2, 0, error)
        || !drawText(renderer, assets.bodyFont, localization.text("hud.controlsMove"), at(1072, 594), textScale,
            TextSoft, NE::TextAlignment::Left, 160, 2, 0, error)
        || !drawText(renderer, assets.bodyFont, localization.text("hud.controlsLaunch"), at(1072, 618), textScale,
            TextSoft, NE::TextAlignment::Left, 160, 2, 0, error)
        || !drawText(renderer, assets.bodyFont, localization.text("hud.controlsPause"), at(1072, 642), textScale,
            TextSoft, NE::TextAlignment::Left, 160, 2, 0, error)) {
        return false;
    }

    if (arena->waitingForLaunch() && mode == Mode::Playing) {
        const float pulse = 0.72F + 0.24F * std::sin(static_cast<float>(realTime) * 4.2F);
        NE::DrawOptions pill;
        pill.color = NE::Color{0.015F, 0.035F, 0.075F, 0.62F};
        pill.layer = 1;
        renderer.drawRectangle(NE::Rect{originX + 448, originY + 566, 384, 34}, pill);
        NE::DrawOptions edge;
        edge.color = NE::Color{0.50F, 0.92F, 1.0F, 0.24F};
        edge.layer = 1;
        renderer.drawRectangle(NE::Rect{originX + 448, originY + 566, 384, 1}, edge);
        if (!drawText(renderer, assets.bodyFont, localization.text("hud.launchHint"),
                at(448, 573), textScale, NE::Color{0.66F, 0.95F, 1.0F, pulse}, NE::TextAlignment::Center,
                384, 3, 0, error)) {
            return false;
        }
    }
    return true;
}

void Game::drawShade(NE::Renderer2D& renderer, float alpha)
{
    renderer.setUiView(hudView);
    NE::DrawOptions options;
    options.color = NE::Color{0.008F, 0.014F, 0.035F, alpha};
    options.layer = 0;
    renderer.drawRectangle(NE::Rect{0, 0, hudView.size.width, hudView.size.height}, options);
}

bool Game::onRender(const NE::FrameInfo& frame, Platform::Error& error)
{
    if (frame.window.minimized || frame.window.width <= 0 || frame.window.height <= 0) {
        return true;
    }
    realTime = frame.realTime;
    beginFrame(frame.window.width, frame.window.height, ClearColor);
    NE::Renderer2D& renderer = getRenderer();
    NE::ResourceError failure;
    bool drawn = true;

    if (mode == Mode::Menu) {
        renderer.setWorldView(baseView);
        drawn = drawMenuWorld(renderer, failure);
        if (drawn && menu->needsDim()) {
            drawShade(renderer, 0.56F);
        }
        if (drawn) {
            drawn = menu->draw(renderer, failure);
        }
    } else {
        NE::Camera2 cameraForFrame = camera;
        if (mode == Mode::Playing && profile.settings.screenShake && arena) {
            const float trauma = arena->shakeTrauma();
            const float strength = trauma * trauma * 11.0F;
            cameraForFrame.position.x += std::sin(static_cast<float>(realTime) * 47.0F) * strength;
            cameraForFrame.position.y += std::cos(static_cast<float>(realTime) * 59.0F) * strength * 0.72F;
        }
        NE::CameraView renderView;
        NE::CameraError cameraError = NE::CameraError::None;
        if (!cameraForFrame.createView(NE::Viewport{0, 0, frame.window.width, frame.window.height},
                renderView, cameraError)) {
            Platform::Error frameError;
            endFrame(frameError);
            error = Platform::Error{ErrorTitle, "Cannot configure the game view.", {}};
            return false;
        }
        renderer.setWorldView(renderView);
        NE::DrawOptions background;
        background.layer = -20;
        renderer.drawTexture(assets.backdrop, NE::Rect{-24, -16, ReferenceWidth + 48, ReferenceHeight + 32},
            background);
        if (arena) {
            arena->draw(renderer);
        }
        drawn = drawHud(renderer, failure);
        if (drawn && mode != Mode::Playing) {
            drawShade(renderer, 0.62F);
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
        Profile candidate = profile;
        if (!persistProfile(candidate, saveError)) {
            error = Platform::Error{ErrorTitle, saveError, {}};
            return false;
        }
        profile = std::move(candidate);
    }
    return true;
}
}
