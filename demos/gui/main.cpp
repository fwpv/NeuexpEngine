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
constexpr double StatusMessageSeconds = 4;
constexpr NE::Color SceneBackground{0.025F, 0.045F, 0.075F, 1};
constexpr NE::Color PauseShadeColor{0, 0, 0, 0.55F};

enum class Mode
{
    Menu,
    Playing,
    Paused
};

// Приложение связывает окно, меню и игровую сцену: выбирает активный экран,
// передаёт ему ввод, обновление и отрисовку, а общие ресурсы загружает один раз.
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
        if (!loadResources(error)) {
            return false;
        }
        bool vsyncAvailable = false;
        applySavedVSync(vsyncAvailable);
        if (!startupProblem_.empty()) {
            std::cerr << startupProblem_ << '\n';
        }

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
        ready_ = true;
        return true;
    }

    bool onInput(const NE::FrameInfo& frame, Platform::Error& error) override
    {
        realTime_ = frame.realTime;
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

    // Сообщение статусной строки живёт StatusMessageSeconds; затем строка снова
    // показывает подсказку или причину недоступности сохранения.
    bool onPrepareFrame(const NE::FrameInfo& frame, Platform::Error&) override
    {
        if (!statusMessage_.empty() && frame.realTime >= statusMessageDeadline_) {
            statusMessage_.clear();
            refreshStatus();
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
            // Меню настроек перекрывает сцену: пока панель открыта, HUD скрыт.
            scene_->setHudVisible(mode_ == Mode::Playing || !menu_->settingsOpen());
            drawn = scene_->draw(renderer, failure);
        }
        // Статусная строка входит в затемнение паузы, поэтому в меню она рисуется
        // последней, а на паузе — до затемнения.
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

    bool loadResources(Platform::Error& error)
    {
        NE::ResourceFiles files;
        NE::ResourceError failure;
        if (!files.initialize(failure)) {
            error = Platform::Error{ErrorTitle, failure.message, {}};
            return false;
        }
        if (!loadSkin(files, error)) {
            return false;
        }
        if (!loadFont(files, error)) {
            return false;
        }
        return loadLocalization(files, error);
    }

    bool loadLocalization(const NE::ResourceFiles& files, Platform::Error& error)
    {
        std::filesystem::path path;
        NE::ResourceError resolveError;
        if (!files.resolve("lang/ui.lang", path, resolveError)) {
            error = Platform::Error{ErrorTitle, resolveError.message, {}};
            return false;
        }
        NE::StorageError storageError;
        if (!localization_.load(path, storageError)) {
            error = Platform::Error{ErrorTitle, storageError.message, {}};
            return false;
        }
        if (!localization_.hasLanguage("en") || !localization_.hasLanguage("ru")) {
            error = Platform::Error{ErrorTitle,
                "The localization table must contain ru and en.", {}};
            return false;
        }
        if (localization_.keys("ru") != localization_.keys("en")) {
            error = Platform::Error{ErrorTitle,
                "The ru and en localization tables have different keys.", {}};
            return false;
        }
        localization_.setFallbackLanguage("en");
        const std::string wanted = profile_.settings.language;
        if (localization_.setLanguage(wanted)) {
            return true;
        }
        localization_.setLanguage("en");
        profile_.settings.language = "en";
        std::cerr << "Language '" << wanted << "' is not available; using 'en'." << '\n';
        return true;
    }

    bool loadSkin(const NE::ResourceFiles& files, Platform::Error& error)
    {
        NE::ResourceError failure;
        NE::Texture texture;
        if (!getRenderer().loadTexture(files, "gui/btns.png", texture, failure)) {
            error = Platform::Error{ErrorTitle, failure.message, {}};
            return false;
        }
        if (!resources_.atlas.load(texture, files, "gui/gui_atlas.txt", failure)) {
            error = Platform::Error{ErrorTitle, failure.message, {}};
            return false;
        }
        if (!resources_.skin.load(resources_.atlas)) {
            error = Platform::Error{ErrorTitle, "Cannot build the GUI skin from the atlas.", {}};
            return false;
        }
        return true;
    }

    bool loadFont(const NE::ResourceFiles& files, Platform::Error& error)
    {
        NE::ResourceError failure;
        if (!getRenderer().loadFont(files, "font/fnt14.fnt", resources_.font, failure)) {
            error = Platform::Error{ErrorTitle, failure.message, {}};
            return false;
        }
        return true;
    }

    // Спрашивает у движка доступность VSync и включает сохранённый режим.
    // Недоступный режим выключается и в профиле, чтобы чекбокс не обещал лишнего.
    void applySavedVSync(bool& available)
    {
        available = false;
        Platform::Error queryError;
        if (!queryVSyncSupport(available, queryError)) {
            std::cerr << queryError.message << '\n';
        }
        std::string error;
        if (!setVSyncEnabled(available && profile_.settings.vsync, error)) {
            std::cerr << error << '\n';
            profile_.settings.vsync = false;
            available = false;
            return;
        }
        if (!available) {
            profile_.settings.vsync = false;
        }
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
        callbacks.selectLanguage = [this](const std::string& code, std::string& error) {
            return selectLanguage(code, error);
        };
        callbacks.showMessage = [this](const std::string& text) { showMessage(text); };
        return callbacks;
    }

    // Применяет настройки целиком: язык, VSync, профиль и сцену. При ошибке
    // возвращает включённый режим кадров к прежнему значению.
    bool applyProfile(const GuiDemo::Settings& settings, const GuiDemo::Controls& controls,
        std::string& error)
    {
        if (!selectLanguage(settings.language, error)) {
            return false;
        }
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
        applyStatusStyle();
        showMessage(localization_.text("settings.saved") + " / " + profileFileName());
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

    // Показывает выбранный язык в меню и HUD, но не меняет профиль:
    // запись выполняет applyProfile при применении настроек.
    bool selectLanguage(const std::string& code, std::string& error)
    {
        if (!localization_.setLanguage(code)) {
            error = "The selected language is not available.";
            return false;
        }
        scene_->retranslate();
        return true;
    }

    void buildStatusBar()
    {
        status_ = std::make_shared<UI::Label>();
        UI::Placement placement;
        placement.size = NE::Size2{0, StatusBarHeight};
        placement.horizontal = UI::Align::Stretch;
        placement.vertical = UI::Align::End;
        // Служебная строка не масштабируется вместе с интерфейсом: длинное сообщение
        // должно помещаться в одну строку при минимальной ширине окна.
        placement.scaleMode = UI::ScaleMode::Pixels;
        status_->setPlacement(placement);
        applyStatusStyle();

        const auto footer = std::make_shared<UI::Screen>();
        footer->add(status_);
        statusGui_.setScreen(footer);
        refreshStatus();
    }

    // Статусная строка общая для всех экранов и следует применённым настройкам:
    // предпросмотр в открытых настройках её не меняет.
    void applyStatusStyle()
    {
        GuiDemo::resetStyle(status_->style(), profile_.settings, resources_.font);
    }

    // Статусная строка: сначала недоступность сохранения профиля, затем последнее
    // сообщение, иначе подсказка. Причина отказа профиля остаётся в журнале:
    // сообщение движка не помещается в одну строку вместе с переводом.
    void refreshStatus()
    {
        if (!profileWritable_ || profilePath_.empty()) {
            status_->setText(localization_.text("status.profileProblem"));
            return;
        }
        if (!statusMessage_.empty()) {
            status_->setText(statusMessage_);
            return;
        }
        status_->setText(localization_.text("status.hint"));
    }

    void showMessage(const std::string& text)
    {
        statusMessage_ = text;
        statusMessageDeadline_ = realTime_ + StatusMessageSeconds;
        std::cerr << text << '\n';
        refreshStatus();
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

    // Настраивает виды меню, сцены, статусной строки и затемнения под текущее окно
    // и масштаб. Вызывается из onInput, чтобы попадания мышью в этом же кадре
    // считались по актуальному размеру окна.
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
        renderer.drawRectangle(NE::Rect{0, 0, shadeView_.size.width, shadeView_.size.height}, PauseShadeColor);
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
    double statusMessageDeadline_ = 0;
    double realTime_ = 0;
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
