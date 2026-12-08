#include "menu.h"
#include "profile.h"
#include "scene.h"
#include "ui_text.h"
#include "ui_theme.h"

#include "app/application.h"
#include "app/entry_point.h"
#include "gui/context.h"
#include "app/input.h"
#include "app/platform.h"
#include "graphics/renderer.h"
#include "core/resources.h"
#include "core/texture.h"
#include "graphics/ui_view.h"
#include "localization/localization.h"
#include "storage/storage_error.h"

#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace NE = NeuexpEngine;
namespace UI = NE::Gui;
using GuiDemo::textKey;
using GuiDemo::UiText;

constexpr char WindowTitle[] = "GUI / Orbital menu";
constexpr char ErrorTitle[] = "GUI demo";
constexpr float StatusBarHeight = 34;
constexpr NE::Color SceneBackground{0.025F, 0.045F, 0.075F, 1};
constexpr NE::Color PauseShadeColor{0, 0, 0, 0.55F};

enum class Mode
{
    Menu,
    Playing,
    Paused
};

namespace
{
void appendProblem(std::string& problem, const std::string& message)
{
    if (message.empty()) {
        return;
    }
    if (!problem.empty()) {
        problem += " / ";
    }
    problem += message;
}
}

// Приложение связывает окно, меню и игровую сцену:
// выбирает активный экран, передаёт ему ввод,
// обновление и отрисовку, а общие ресурсы загружает один раз.
// Здесь же хранится профиль: меню и сцена только сообщают о действиях.
class GuiDemoApplication final : public NE::Application
{
public:
    GuiDemoApplication(GuiDemo::Profile profile, std::filesystem::path profilePath,
        std::string startupProblem, bool profileWritable)
        : profile_(std::move(profile))
        , profilePath_(std::move(profilePath))
        , startupProblem_(std::move(startupProblem))
        , profileWritable_(profileWritable)
    {
    }

private:
    bool onStart(Platform::Error& error) override
    {
        if (!initializeRenderer(error)) {
            return false;
        }
        std::string problem = loadResources();
        bool vsyncAvailable = false;
        appendProblem(problem, applySavedVSync(vsyncAvailable));
        appendProblem(problem, startupProblem_);

        menu_ = std::make_unique<GuiDemo::Menu>(profile_.settings, profile_.controls, resources_,
            localization_, vsyncAvailable, makeMenuCallbacks());
        menu_->build();
        scene_ = std::make_unique<GuiDemo::GameScene>(resources_, localization_,
            [this] { pauseGame(); }, profile_.bestFlightTime);
        scene_->build();
        scene_->applySettings(profile_.settings, profile_.controls);
        buildStatusBar();
        mode_ = Mode::Menu;
        menu_->showMain();

        if (!problem.empty()) {
            showMessage(problem);
        }
        ready_ = true;
        return true;
    }

    bool onInput(const NE::FrameInfo& frame, Platform::Error& error) override
    {
        if (!configure(frame, error)) {
            return false;
        }
        for (const NE::Event& event : Platform::getInput().events()) {
            if (mode_ == Mode::Playing) {
                if (scene_->handle(event)) {
                    continue;
                }
                if (event.type == NE::EventType::KeyPressed && event.key == NE::Key::Escape
                    && !event.repeat) {
                    pauseGame();
                }
            } else {
                menu_->handle(event);
            }
        }
        return true;
    }

    bool onUpdate(const NE::FrameInfo& frame, Platform::Error&) override
    {
        if (mode_ == Mode::Playing) {
            scene_->update(frame.deltaTime);
        }
        return true;
    }

    bool onRender(const NE::FrameInfo& frame, Platform::Error& error) override
    {
        beginFrame(frame.window.width, frame.window.height, SceneBackground);
        auto& renderer = getRenderer();
        NE::ResourceError failure;
        bool drawn = true;
        if (mode_ != Mode::Menu) {
            const bool withHud = mode_ == Mode::Playing || !menu_->settingsOpen();
            drawn = scene_->draw(renderer, withHud, failure);
        }
        // Статусная строка входит в затемнение паузы, поэтому в меню она
        // рисуется поверх меню, а на паузе — до затемнения.
        if (drawn && mode_ != Mode::Menu) {
            drawn = statusGui_.draw(renderer, failure);
        }
        if (drawn && mode_ == Mode::Paused) {
            drawPauseShade(renderer);
        }
        if (drawn && mode_ != Mode::Playing) {
            drawn = menu_->draw(renderer, failure);
        }
        if (drawn && mode_ == Mode::Menu) {
            drawn = statusGui_.draw(renderer, failure);
        }
        const bool finished = endFrame(error);
        if (!drawn) {
            error = Platform::Error{ErrorTitle, failure.message, {}};
        }
        return drawn && finished;
    }

    bool onStop(Platform::Error& error) override
    {
        if (!ready_ || !profileWritable_ || profilePath_.empty()) {
            return true;
        }
        std::string message;
        if (!storeProfile(profile_, message)) {
            error = Platform::Error{ErrorTitle, message, {}};
            return false;
        }
        return true;
    }

    std::string loadResources()
    {
        NE::ResourceFiles files;
        NE::ResourceError failure;
        if (!files.initialize(failure)) {
            resources_.skinReady = false;
            profile_.settings.images = false;
            profile_.settings.bitmapText = false;
            return failure.message;
        }
        std::string problem;
        std::string skinError;
        if (!loadSkin(files, skinError)) {
            appendProblem(problem, skinError);
        }
        std::string fontError;
        if (!loadFont(files, fontError)) {
            appendProblem(problem, fontError);
        }
        std::string localizationProblem;
        loadLocalization(files, localizationProblem);
        appendProblem(problem, localizationProblem);
        if (!resources_.skinReady) {
            profile_.settings.images = false;
        }
        if (!resources_.font.isValid()) {
            profile_.settings.bitmapText = false;
        }
        return problem;
    }

    void loadLocalization(const NE::ResourceFiles& files, std::string& problem)
    {
        std::filesystem::path path;
        NE::ResourceError resolveError;
        if (!files.resolve("lang/ui.lang", path, resolveError)) {
            appendProblem(problem, resolveError.message);
            return;
        }
        NE::StorageError storageError;
        if (!localization_.load(path, storageError)) {
            appendProblem(problem, storageError.message);
            return;
        }
        const bool hasEnglish = localization_.hasLanguage("en");
        const bool hasRussian = localization_.hasLanguage("ru");
        if (!hasEnglish || !hasRussian) {
            appendProblem(problem, "The localization table must contain ru and en.");
        } else if (localization_.keys("ru") != localization_.keys("en")) {
            appendProblem(problem, "The ru and en localization tables have different keys.");
        }
        std::string missing;
        for (const std::string_view key : GuiDemo::UiTextKeys) {
            if (localization_.hasKey(key)) {
                continue;
            }
            if (!missing.empty()) {
                missing += ", ";
            }
            missing += key;
        }
        if (!missing.empty()) {
            appendProblem(problem, "Missing translations: " + missing + ".");
        }
        if (hasEnglish) {
            localization_.setFallbackLanguage("en");
        } else if (hasRussian) {
            localization_.setFallbackLanguage("ru");
        }
        const std::string wanted = profile_.settings.language;
        if (localization_.setLanguage(wanted)) {
            return;
        }
        std::string selected;
        if (hasEnglish) {
            selected = "en";
        } else if (hasRussian) {
            selected = "ru";
        }
        if (selected.empty()) {
            appendProblem(problem, "The localization table contains no ru or en language.");
            return;
        }
        localization_.setLanguage(selected);
        profile_.settings.language = selected;
        appendProblem(problem, "Language '" + wanted + "' is not available; using '"
            + selected + "'.");
    }

    bool loadSkin(const NE::ResourceFiles& files, std::string& error)
    {
        NE::ResourceError failure;
        NE::Texture texture;
        if (!getRenderer().loadTexture(files, "gui/btns.png", texture, failure)) {
            error = failure.message;
            return false;
        }
        if (!resources_.atlas.load(texture, files, "gui/gui_atlas.txt", failure)) {
            error = failure.message;
            return false;
        }
        if (!resources_.skin.load(resources_.atlas)) {
            error = "Cannot build the GUI skin from the atlas.";
            return false;
        }
        resources_.skinReady = true;
        return true;
    }

    bool loadFont(const NE::ResourceFiles& files, std::string& error)
    {
        NE::ResourceError failure;
        if (!getRenderer().loadFont(files, "font/fnt14.fnt", resources_.font, failure)) {
            error = failure.message;
            return false;
        }
        return true;
    }

    std::string applySavedVSync(bool& available)
    {
        std::string error;
        if (!setVSyncEnabled(profile_.settings.vsync, error)) {
            profile_.settings.vsync = false;
            available = false;
            return error;
        }
        if (profile_.settings.vsync) {
            available = true;
            return {};
        }
        available = supportsVSync(error);
        return error;
    }

    // Проверяет поддержку VSync, временно включая его: профиль мог сохранить
    // выключенный режим, а чекбокс должен оставаться доступным.
    bool supportsVSync(std::string& error)
    {
        Platform::Error failure;
        if (!setFrameRateMode(NE::FrameRateMode::VSync, failure)
            || frameRateMode() != NE::FrameRateMode::VSync) {
            return false;
        }
        Platform::Error restoreError;
        if (!setFrameRateMode(NE::FrameRateMode::Limit, restoreError)) {
            error = restoreError.message;
            return false;
        }
        return true;
    }

    bool setVSyncEnabled(bool enabled, std::string& error)
    {
        Platform::Error failure;
        const NE::FrameRateMode mode = enabled
            ? NE::FrameRateMode::VSync : NE::FrameRateMode::Limit;
        if (!setFrameRateMode(mode, failure)) {
            error = failure.message;
            return false;
        }
        if (enabled && frameRateMode() != NE::FrameRateMode::VSync) {
            error = "VSync is unavailable.";
            return false;
        }
        return true;
    }

    GuiDemo::MenuCallbacks makeMenuCallbacks()
    {
        GuiDemo::MenuCallbacks callbacks;
        callbacks.startGame = [this] { startGame(); };
        callbacks.resumeGame = [this] { resumeGame(); };
        callbacks.goToMainMenu = [this] { goToMainMenu(); };
        callbacks.exitApplication = [this] { requestExit(); };
        callbacks.applyProfile = [this](const GuiDemo::Settings& settings,
            const GuiDemo::Controls& controls, std::string& error) {
            return applyProfile(settings, controls, error);
        };
        callbacks.setLanguage = [this](const std::string& code, std::string& error) {
            return changeLanguage(code, error);
        };
        callbacks.showMessage = [this](const std::string& text) { showMessage(text); };
        return callbacks;
    }

    // Применяет настройки целиком: VSync, профиль и сцена. При ошибке
    // сохранения возвращает включённый режим кадров к прежнему значению.
    bool applyProfile(const GuiDemo::Settings& settings, const GuiDemo::Controls& controls,
        std::string& error)
    {
        const bool vsyncChanged = settings.vsync != profile_.settings.vsync;
        if (vsyncChanged && !setVSyncEnabled(settings.vsync, error)) {
            return false;
        }
        GuiDemo::Profile candidate = profile_;
        candidate.settings = settings;
        candidate.controls = controls;
        if (!storeProfile(std::move(candidate), error)) {
            if (vsyncChanged) {
                std::string rollbackError;
                if (!setVSyncEnabled(profile_.settings.vsync, rollbackError)) {
                    error += " / " + rollbackError;
                }
            }
            return false;
        }
        scene_->applySettings(profile_.settings, profile_.controls);
        showMessage(localization_.text(textKey(UiText::SettingsSaved)) + " / " + profileFileName());
        return true;
    }

    // Сохраняет профиль вместе с текущим размером окна и рекордом сцены.
    bool storeProfile(GuiDemo::Profile candidate, std::string& error)
    {
        candidate.bestFlightTime = scene_->bestTime();
        Platform::WindowState window;
        Platform::Error stateError;
        if (!Platform::getWindowState(window, stateError)) {
            error = stateError.message;
            return false;
        }
        if (window.width >= GuiDemo::MinimumWindowWidth
            && window.height >= GuiDemo::MinimumWindowHeight) {
            candidate.window.width = window.width;
            candidate.window.height = window.height;
        }
        if (!GuiDemo::saveProfile(profilePath_, candidate, error)) {
            return false;
        }
        profile_ = std::move(candidate);
        profileWritable_ = true;
        return true;
    }

    bool changeLanguage(const std::string& code, std::string& error)
    {
        if (!localization_.hasLanguage(code)) {
            error = "The selected language is not available.";
            return false;
        }
        const NE::Localization previousLocalization = localization_;
        const std::string previousLanguage = profile_.settings.language;
        localization_.setLanguage(code);
        profile_.settings.language = code;
        if (!storeProfile(profile_, error)) {
            localization_ = previousLocalization;
            profile_.settings.language = previousLanguage;
            return false;
        }
        scene_->retranslate();
        showMessage(localization_.text(textKey(UiText::SettingsLanguageSaved)));
        return true;
    }

    void buildStatusBar()
    {
        status_ = std::make_shared<UI::Label>();
        UI::Placement placement;
        placement.size = NE::Size2{0, StatusBarHeight};
        placement.horizontal = UI::Align::Stretch;
        placement.vertical = UI::Align::End;
        placement.scaleMode = UI::ScaleMode::Pixels;
        status_->setPlacement(placement);
        status_->style().debugPixel = 1;

        auto footer = std::make_shared<UI::Screen>();
        footer->add(status_);
        statusGui_.setScreen(footer);
        refreshStatus();
    }

    void refreshStatus()
    {
        std::string hint = localization_.text(textKey(UiText::StatusHint));
        if (!profilePath_.empty()) {
            hint += " / " + profileFileName();
        }
        status_->setText(statusMessage_.empty() ? hint : statusMessage_);
    }

    void showMessage(const std::string& text)
    {
        statusMessage_ = text;
        status_->setText(text);
        std::cerr << text << '\n';
    }

    std::string profileFileName() const
    {
        return profilePath_.filename().u8string();
    }

    void startGame()
    {
        mode_ = Mode::Playing;
        setPaused(false);
        scene_->reset();
    }

    void pauseGame()
    {
        mode_ = Mode::Paused;
        setPaused(true);
        menu_->showPause();
    }

    void resumeGame()
    {
        mode_ = Mode::Playing;
        setPaused(false);
    }

    void goToMainMenu()
    {
        mode_ = Mode::Menu;
        setPaused(false);
        menu_->showMain();
    }

    bool configure(const NE::FrameInfo& frame, Platform::Error& error)
    {
        if (frame.window.minimized) {
            return true;
        }
        const NE::Viewport viewport{0, 0, frame.window.width, frame.window.height};
        const float scale = menu_->scale();
        if (!menu_->setViewport(viewport, scale)) {
            error = Platform::Error{ErrorTitle, "Cannot configure the menu viewport.", {}};
            return false;
        }
        if (!scene_->setViewport(viewport, scale)) {
            error = Platform::Error{ErrorTitle, "Cannot configure the scene viewport.", {}};
            return false;
        }
        if (!statusGui_.setViewport(viewport)) {
            error = Platform::Error{ErrorTitle, "Cannot configure the status bar viewport.", {}};
            return false;
        }
        NE::UiCanvas canvas;
        NE::UiError canvasError = NE::UiError::None;
        if (!canvas.createView(viewport, shadeView_, canvasError)) {
            error = Platform::Error{ErrorTitle, "Cannot configure the pause shade viewport.", {}};
            return false;
        }
        return true;
    }

    void drawPauseShade(NE::Renderer2D& renderer) const
    {
        renderer.setUiView(shadeView_);
        renderer.drawRectangle(NE::Rect{0, 0, shadeView_.size.width, shadeView_.size.height},
            PauseShadeColor);
    }

    GuiDemo::Profile profile_;
    NE::Localization localization_;
    GuiDemo::UiResources resources_;
    std::filesystem::path profilePath_;
    std::string startupProblem_;
    bool profileWritable_ = false;
    bool ready_ = false;
    std::unique_ptr<GuiDemo::Menu> menu_;
    std::unique_ptr<GuiDemo::GameScene> scene_;
    UI::Context statusGui_;
    std::shared_ptr<UI::Label> status_;
    NE::UiView shadeView_;
    std::string statusMessage_;
    Mode mode_ = Mode::Menu;
};

int NeuexpEngine::applicationMain()
{
    GuiDemo::Profile profile;
    std::filesystem::path profilePath;
    std::string profileProblem;
    bool profileWritable = true;

    NE::ResourceError pathError;
    std::filesystem::path directory;
    if (!NE::executableDirectory(directory, pathError)) {
        profileProblem = pathError.message;
        profileWritable = false;
    } else {
        profilePath = directory / GuiDemo::ProfileFileName;
        std::string error;
        if (!GuiDemo::loadProfile(profilePath, profile, error)) {
            profileProblem = error;
            profileWritable = false;
        }
    }

    GuiDemoApplication application(profile, profilePath, profileProblem, profileWritable);
    NE::ApplicationOptions options;
    options.window.title = WindowTitle;
    options.window.width = profile.window.width;
    options.window.height = profile.window.height;
    options.window.minimumWidth = GuiDemo::MinimumWindowWidth;
    options.window.minimumHeight = GuiDemo::MinimumWindowHeight;
    Platform::Error error;
    if (!application.run(options, error)) {
        Platform::reportError(error);
        return 1;
    }
    return 0;
}
