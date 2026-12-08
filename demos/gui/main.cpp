#include "menu.h"
#include "profile.h"
#include "scene.h"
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
#include <utility>

namespace NE = NeuexpEngine;
namespace UI = NE::Gui;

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
        const std::string resourcesProblem = loadResources();
        bool vsyncAvailable = false;
        const std::string vsyncProblem = applySavedVSync(vsyncAvailable);

        menu_ = std::make_unique<GuiDemo::Menu>(profile_.settings, profile_.controls, resources_,
            localization_, vsyncAvailable, makeMenuCallbacks());
        menu_->build();
        scene_ = std::make_unique<GuiDemo::GameScene>(resources_, localization_,
            [this] { pauseGame(); });
        scene_->build();
        scene_->applySettings(profile_.settings, profile_.controls);
        buildStatusBar();
        mode_ = Mode::Menu;
        menu_->showMain();

        if (!resourcesProblem.empty()) {
            showMessage(resourcesProblem);
        }
        if (!vsyncProblem.empty()) {
            showMessage(vsyncProblem);
        }
        if (!startupProblem_.empty()) {
            showMessage(startupProblem_);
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
        if (drawn && mode_ == Mode::Paused) {
            drawn = statusGui_.draw(renderer, failure);
            if (drawn) {
                drawPauseShade(renderer, frame);
            }
            if (drawn) {
                drawn = menu_->draw(renderer, failure);
            }
        } else {
            if (drawn && mode_ != Mode::Playing) {
                drawn = menu_->draw(renderer, failure);
            }
            if (drawn) {
                drawn = statusGui_.draw(renderer, failure);
            }
        }
        const bool finished = endFrame(error);
        if (!drawn) {
            error = Platform::Error{ErrorTitle, failure.message, {}};
        }
        return drawn && finished;
    }

    // Затемняет сцену и HUD под меню паузы; само меню рисуется после слоя.
    void drawPauseShade(NE::Renderer2D& renderer, const NE::FrameInfo& frame) const
    {
        NE::UiCanvas canvas;
        NE::UiView view;
        NE::UiError error = NE::UiError::None;
        const NE::Viewport viewport{0, 0, frame.window.width, frame.window.height};
        if (!canvas.createView(viewport, view, error)) {
            return;
        }
        renderer.setUiView(view);
        renderer.drawRectangle(NE::Rect{0, 0, view.size.width, view.size.height}, PauseShadeColor);
    }

    bool onStop(Platform::Error& error) override
    {
        if (!ready_ || !profileWritable_ || profilePath_.empty()) {
            return true;
        }
        Platform::WindowState window;
        if (!Platform::getWindowState(window, error)) {
            return false;
        }
        GuiDemo::Profile candidate = profile_;
        if (window.width >= GuiDemo::MinimumWindowWidth
            && window.height >= GuiDemo::MinimumWindowHeight) {
            candidate.window.width = window.width;
            candidate.window.height = window.height;
        }
        std::string message;
        if (!GuiDemo::saveProfile(profilePath_, candidate, message)) {
            error = Platform::Error{ErrorTitle, message, {}};
            return false;
        }
        profile_ = std::move(candidate);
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
        Platform::Error failure;
        const NE::FrameRateMode wanted = profile_.settings.vsync
            ? NE::FrameRateMode::VSync : NE::FrameRateMode::Limit;
        if (!setFrameRateMode(wanted, failure)) {
            available = false;
            profile_.settings.vsync = false;
            return failure.message;
        }
        if (profile_.settings.vsync) {
            available = frameRateMode() == NE::FrameRateMode::VSync;
            if (!available) {
                profile_.settings.vsync = false;
                return "VSync is unavailable.";
            }
            return {};
        }
        // Проверяем поддержку, чтобы чекбокс оставался доступным для включения.
        Platform::Error probeError;
        const bool supported = setFrameRateMode(NE::FrameRateMode::VSync, probeError)
            && frameRateMode() == NE::FrameRateMode::VSync;
        if (supported) {
            Platform::Error restoreError;
            setFrameRateMode(NE::FrameRateMode::Limit, restoreError);
        }
        available = supported;
        return {};
    }

    GuiDemo::MenuCallbacks makeMenuCallbacks()
    {
        GuiDemo::MenuCallbacks callbacks;
        callbacks.startGame = [this] { startGame(); };
        callbacks.resumeGame = [this] { resumeGame(); };
        callbacks.goToMainMenu = [this] { goToMainMenu(); };
        callbacks.exitApplication = [this] { requestExit(); };
        callbacks.settingsApplied = [this] {
            scene_->applySettings(profile_.settings, profile_.controls);
        };
        callbacks.setVSync = [this](bool enabled, std::string& error) {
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
        };
        callbacks.saveProfile = [this](const GuiDemo::Settings& settings,
            const GuiDemo::Controls& controls, std::string& error) {
            return applyAndSaveSettings(settings, controls, error);
        };
        callbacks.setLanguage = [this](const std::string& code, std::string& error) {
            return changeLanguage(code, error);
        };
        callbacks.showMessage = [this](const std::string& text) { showMessage(text); };
        return callbacks;
    }

    bool saveProfileCandidate(GuiDemo::Profile candidate, std::string& error)
    {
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

    bool applyAndSaveSettings(const GuiDemo::Settings& settings,
        const GuiDemo::Controls& controls, std::string& error)
    {
        GuiDemo::Profile candidate = profile_;
        candidate.settings = settings;
        candidate.controls = controls;
        return saveProfileCandidate(std::move(candidate), error);
    }

    bool changeLanguage(const std::string& code, std::string& error)
    {
        const NE::Localization previousLocalization = localization_;
        if (!localization_.setLanguage(code)) {
            error = "The selected language is not available.";
            return false;
        }
        const std::string previous = profile_.settings.language;
        profile_.settings.language = code;
        if (!saveProfileCandidate(profile_, error)) {
            profile_.settings.language = previous;
            localization_ = previousLocalization;
            return false;
        }
        scene_->retranslate();
        refreshStatus();
        return true;
    }

    void buildStatusBar()
    {
        // Подпись статусной строки
        status_ = std::make_shared<UI::Label>();
        UI::Placement placement;
        placement.size = NE::Size2{0, StatusBarHeight};
        placement.horizontal = UI::Align::Stretch;
        placement.vertical = UI::Align::End;
        placement.scaleMode = UI::ScaleMode::Pixels;
        status_->setPlacement(placement);
        status_->style().debugPixel = 1;

        // Экран статусной строки
        auto footer = std::make_shared<UI::Screen>();
        footer->add(status_);
        statusGui_.setScreen(footer);
        refreshStatus();
    }

    void refreshStatus()
    {
        statusHint_ = localization_.text("status.hint") + " / "
            + std::string(GuiDemo::ProfileFileName);
        status_->setText(statusMessage_.empty() ? statusHint_ : statusMessage_);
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
        return true;
    }

    void showMessage(const std::string& text)
    {
        statusMessage_ = text;
        status_->setText(text);
        std::cerr << text << '\n';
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
    std::string statusHint_;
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
