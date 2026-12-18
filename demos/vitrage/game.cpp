#include "game.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>

namespace Vitrage
{
namespace NE = NeuexpEngine;

namespace
{
constexpr char ErrorTitle[] = "VITRAGE";
constexpr NE::Color ClearColor{Theme::PaperShade};
constexpr NE::Color Ink{Theme::Ink};
constexpr NE::Color TextMain{Theme::Ink};
constexpr NE::Color TextSoft{Theme::InkSoft};
constexpr NE::Color Accent{Theme::Vermilion};
constexpr NE::Color Teal{Theme::Teal};
constexpr NE::Color Warm{Theme::Ochre};
constexpr float HudPanelWidth = 192;
constexpr float HudPanelTop = 90;
constexpr float HudPanelHeight = 600;
constexpr std::array<UpgradeKind, 4> TimedUpgrades{
    UpgradeKind::Wide, UpgradeKind::Laser, UpgradeKind::Slow, UpgradeKind::Shield};

bool drawTextFiltered(NE::Renderer2D& renderer, const NE::BitmapFont& font, std::string_view text,
    NE::Vector2 position, float scale, NE::Color color, NE::TextAlignment alignment,
    float wrapWidth, int layer, float order, NE::ResourceError& error, NE::TextureFilter filter,
    float lineSpacing = 0)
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
    renderer.drawText(layout, position, draw, filter);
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
        NE::Color{0.992F, 0.965F, 0.902F, 0.97F}, NE::Color{0.918F, 0.851F, 0.733F, 0.97F}, options);
    options.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.88F};
    options.order = 1;
    renderer.drawRectangle(NE::Rect{x, y, width, 2}, options);
    renderer.drawRectangle(NE::Rect{x, y + height - 2, width, 2}, options);
    renderer.drawRectangle(NE::Rect{x, y + 2, 2, height - 4}, options);
    renderer.drawRectangle(NE::Rect{x + width - 2, y + 2, 2, height - 4}, options);
    options.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.20F};
    renderer.drawRectangle(NE::Rect{x + 7, y + 7, width - 14, 1}, options);
    renderer.drawRectangle(NE::Rect{x + 7, y + height - 8, width - 14, 1}, options);
    renderer.drawRectangle(NE::Rect{x + 7, y + 8, 1, height - 16}, options);
    renderer.drawRectangle(NE::Rect{x + width - 8, y + 8, 1, height - 16}, options);
    options.color = Accent;
    options.order = 2;
    renderer.drawRectangle(NE::Rect{x + 9, y + 6, 26, 3}, options);
    renderer.drawRectangle(NE::Rect{x + width - 35, y + height - 9, 26, 3}, options);
}

void drawSeparator(NE::Renderer2D& renderer, float x, float y, float width, int layer)
{
    NE::DrawOptions options;
    options.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.20F};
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

    applyTextureFiltering(profile.settings.textureFiltering);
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

bool Game::persistProfile(Profile& candidate, std::string& error)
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
    const std::string appliedLanguage = profile.settings.language;
    auto restoreAppliedState = [this, &appliedLanguage, &error]() {
        audio.setVolume(profile.settings.soundVolume);
        applyTextureFiltering(profile.settings.textureFiltering);
        if (localization.language() != appliedLanguage && !localization.setLanguage(appliedLanguage)) {
            error += " / Cannot restore the interface language.";
        }
    };

    if (!localization.hasLanguage(settings.language)) {
        error = "The selected language is not available.";
        restoreAppliedState();
        return false;
    }
    if (settings.vsync && !vsyncAvailable) {
        error = localization.text("settings.vsyncUnavailable");
        restoreAppliedState();
        return false;
    }
    const bool vsyncChanged = settings.vsync != profile.settings.vsync;
    if (vsyncChanged && !applyVSync(settings.vsync, error)) {
        restoreAppliedState();
        return false;
    }
    if (localization.language() != settings.language && !localization.setLanguage(settings.language)) {
        error = "The selected language is not available.";
        if (vsyncChanged) {
            std::string rollbackError;
            if (!applyVSync(profile.settings.vsync, rollbackError)) {
                error += " / " + rollbackError;
            }
        }
        restoreAppliedState();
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
        restoreAppliedState();
        return false;
    }
    profile = std::move(candidate);
    audio.setVolume(profile.settings.soundVolume);
    applyTextureFiltering(profile.settings.textureFiltering);
    menu->setAppliedSettings(profile.settings);
    return true;
}

void Game::applyTextureFiltering(bool enabled)
{
    textureFilteringEnabled = enabled;
    const NE::TextureFilter filter = enabled ? NE::TextureFilter::Linear : NE::TextureFilter::Nearest;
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
    // viewport; общий масштаб держит мир, HUD и меню в одной системе координат.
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

    Profile candidate = profile;
    std::string saveError;
    bool saved = false;
    if (!persistProfile(candidate, saveError)) {
        std::cerr << saveError << '\n';
    } else {
        profile = std::move(candidate);
        saved = true;
    }

    LevelResultView view;
    view.levelScore = levelScore;
    view.clearBonus = clearBonus;
    view.bestScore = best;
    view.newRecord = newRecord;
    view.campaignComplete = levelNumber == LevelCount;
    view.saveFailed = !saved || !profileWritable;

    menu->setProgress(profile.progress);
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
    menu->setProgress(profile.progress);
    menu->showGameOver(view, levelNameKey(currentLevel));
    mode = Mode::GameOver;
    setPaused(true);
    audio.play(SoundId::LevelFail);
}

bool Game::drawText(NE::Renderer2D& renderer, const NE::BitmapFont& font, std::string_view text,
    NE::Vector2 position, float scale, NE::Color color, NE::TextAlignment alignment,
    float wrapWidth, int layer, float order, NE::ResourceError& error, float lineSpacing)
{
    const NE::TextureFilter filter = textureFilteringEnabled
        ? NE::TextureFilter::Linear : NE::TextureFilter::Nearest;
    return drawTextFiltered(renderer, font, text, position, scale, color, alignment, wrapWidth, layer, order,
        error, filter, lineSpacing);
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
        FloatingBlock{BlockKind::Crystal, NE::Vector2{548, 530}, 2.15F, -0.20F, 0.83F},
        FloatingBlock{BlockKind::Hard, NE::Vector2{690, 596}, 1.45F, 0.34F, 0.68F},
        FloatingBlock{BlockKind::Gift, NE::Vector2{156, 604}, 1.50F, 0.12F, 0.65F},
        FloatingBlock{BlockKind::Core, NE::Vector2{404, 636}, 1.25F, -0.42F, 0.62F},
        FloatingBlock{BlockKind::Explosive, NE::Vector2{688, 472}, 0.92F, 0.50F, 0.68F},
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

    // Глифы заголовка масштабируются плавно вместе с окном, но не мельче
    // исходных размеров, поэтому блок собирается по фактическим высотам строк.
    const float viewScale = std::max(0.25F, uiScale);
    auto scaledFont = [viewScale](float desired, int minimum) {
        return std::max(desired * viewScale, static_cast<float>(minimum)) / viewScale;
    };
    const float titleScale = scaledFont(1.95F, 2);
    const float taglineScale = scaledFont(0.92F, 1);
    const float descriptionScale = scaledFont(0.92F, 1);
    float cursorY = 176.0F;

    if (!drawText(renderer, assets.titleFont, localization.text("menu.kicker"), NE::Vector2{116, cursorY},
            taglineScale, NE::Color{Teal.red, Teal.green, Teal.blue, 0.95F}, NE::TextAlignment::Left, 0, -4, 0,
            error)) {
        return false;
    }
    cursorY += assets.titleFont.lineHeight() * taglineScale + 8.0F;

    const std::string title = "VITRAGE";
    if (!drawText(renderer, assets.titleFont, title, NE::Vector2{112, cursorY}, titleScale,
            Accent, NE::TextAlignment::Left, 0, -4, 0, error)) {
        return false;
    }
    cursorY += assets.titleFont.lineHeight() * titleScale + 6.0F;

    if (!drawText(renderer, assets.titleFont, localization.text("menu.tagline"), NE::Vector2{116, cursorY},
            taglineScale, NE::Color{Teal.red, Teal.green, Teal.blue, 0.95F}, NE::TextAlignment::Left, 0, -4, 0,
            error)) {
        return false;
    }
    cursorY += assets.titleFont.lineHeight() * taglineScale + 8.0F;

    // Акцентная линия под заголовком.
    NE::DrawOptions line;
    line.color = Accent;
    line.layer = -3;
    renderer.drawRectangle(NE::Rect{116, cursorY, 124, 3}, line);
    line.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.35F};
    renderer.drawRectangle(NE::Rect{248, cursorY, 58, 3}, line);
    const std::array<NE::Color, 3> diamondColors{{
        NE::Color{0.910F, 0.670F, 0.190F, 0.90F},
        NE::Color{0.141F, 0.545F, 0.533F, 0.80F},
        NE::Color{0.847F, 0.298F, 0.180F, 0.70F},
    }};
    for (int index = 0; index < 3; ++index) {
        const float cx = 330.0F + static_cast<float>(index) * 18.0F;
        const float size = 4.0F - static_cast<float>(index) * 0.7F;
        NE::Polygon diamond{
            NE::Vector2{cx, cursorY + 1 - size}, NE::Vector2{cx + size, cursorY + 1},
            NE::Vector2{cx, cursorY + 1 + size}, NE::Vector2{cx - size, cursorY + 1},
        };
        NE::DrawOptions diamondOptions;
        diamondOptions.color = diamondColors[static_cast<std::size_t>(index)];
        diamondOptions.layer = -3;
        renderer.drawPolygon(diamond, diamondOptions);
    }
    cursorY += 12.0F;

    if (!drawText(renderer, assets.bodyFont, localization.text("menu.description"), NE::Vector2{116, cursorY},
            descriptionScale, NE::Color{TextSoft.red, TextSoft.green, TextSoft.blue, 0.95F},
            NE::TextAlignment::Left, 430, -4, 0, error)) {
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
    // Как и в меню, текст масштабируется плавно, но не мельче исходного размера.
    // textScale переводит масштаб текста в логические единицы HUD.
    const float textScale = std::max(1.0F, uiScale) / uiScale;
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
        const NE::Color color = alive ? Teal
            : NE::Color{TextSoft.red, TextSoft.green, TextSoft.blue, 0.32F};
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
            NE::Color{TextSoft.red, TextSoft.green, TextSoft.blue, 0.90F}, NE::TextAlignment::Left, 176, 2, 0,
            error)) {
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
        const NE::Color tint = upgradeColor(kind);
        const NE::Color iconColor = active ? NE::Color{1, 1, 1, 1} : NE::Color{1, 1, 1, 0.32F};
        drawSpriteInRect(renderer, assets.upgrades[upgradeVisualIndex(kind)],
            NE::Rect{originX + 1072, originY + rowY, 24, 24}, iconColor, 2, 0);
        const NE::Color nameColor = active ? TextMain
            : NE::Color{TextSoft.red, TextSoft.green, TextSoft.blue, 0.80F};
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
                active ? tint : NE::Color{TextSoft.red, TextSoft.green, TextSoft.blue, 0.80F},
                NE::TextAlignment::Right,
                50, 2, 0, error)) {
            return false;
        }
        NE::DrawOptions bar;
        bar.layer = 2;
        bar.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.16F};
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
        bar.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.16F};
        renderer.drawRectangle(NE::Rect{originX + 1072, originY + 430, 160, 6}, bar);
        bar.color = Teal;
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
        pill.color = NE::Color{Ink.red, Ink.green, Ink.blue, 0.88F};
        pill.layer = 1;
        renderer.drawRectangle(NE::Rect{originX + 448, originY + 566, 384, 34}, pill);
        NE::DrawOptions edge;
        edge.color = NE::Color{1.0F, 0.965F, 0.886F, 0.35F};
        edge.layer = 1;
        renderer.drawRectangle(NE::Rect{originX + 448, originY + 566, 384, 1}, edge);
        if (!drawText(renderer, assets.bodyFont, localization.text("hud.launchHint"),
                at(448, 573), textScale, NE::Color{1.0F, 0.965F, 0.886F, pulse}, NE::TextAlignment::Center,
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
    options.color = NE::Color{0.100F, 0.080F, 0.120F, alpha};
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
    NE::Renderer2D& renderer = this->renderer();
    NE::ResourceError failure;
    bool drawn = true;

    if (mode == Mode::Menu) {
        renderer.setWorldView(baseView);
        drawn = drawMenuWorld(renderer, failure);
        if (drawn && menu->needsDim()) {
            drawShade(renderer, 0.42F);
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
            drawShade(renderer, 0.52F);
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
