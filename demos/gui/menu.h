#pragma once

#include "core/camera.h"
#include "gui/context.h"
#include "app/input.h"
#include "graphics/renderer.h"
#include "core/resources.h"
#include "localization/localization.h"
#include "profile.h"
#include "ui_theme.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace GuiDemo
{
// Действия меню; все обработчики заполняет приложение, оно же хранит
// применённые настройки и отвечает за их сохранение.
struct MenuCallbacks
{
    std::function<void()> startGame;
    std::function<void()> resumeGame;
    std::function<void()> goToMainMenu;
    std::function<void()> exitApplication;
    // Применяет настройки и управление: включает VSync, сохраняет профиль
    // и передаёт значения сцене. При ошибке ничего не меняет.
    std::function<bool(const Settings&, const Controls&, std::string&)> applyProfile;
    // Показывает язык в интерфейсе и сцене без изменения профиля: выбор виден
    // сразу, а записывается при применении настроек. При ошибке ничего не меняет.
    std::function<bool(const std::string&, std::string&)> selectLanguage;
    std::function<void(const std::string&)> showMessage;
};

// Экраны меню, настроек и паузы. Класс владеет своим GUI-контекстом,
// ведёт черновик настроек и сообщает приложению о действиях пользователя
// через MenuCallbacks.
class Menu
{
public:
    Menu(const Settings& settings, const Controls& controls, const UiResources& resources,
        const NE::Localization& localization, bool vsyncAvailable, MenuCallbacks callbacks);

    void build();
    void showMain();
    void showPause();
    bool handle(const NE::Event& event);
    bool draw(NE::Renderer2D& renderer, NE::ResourceError& error);
    bool setViewport(const NE::Viewport& viewport, float scale);
    bool settingsOpen() const;
    // Текущий масштаб интерфейса,
    // включая ещё не применённый предпросмотр.
    float scale() const;
    // Подставляет переводы в подписи без пересоздания элементов.
    void retranslate();

private:
    // Панель экрана и её исходный логический размер:
    // окно может уменьшить панель при изменении размера.
    struct Panel
    {
        std::shared_ptr<UI::Container> element;
        NE::Size2 designSize;
    };

    enum class CaptureAction
    {
        None,
        ResetFlight,
        Orbit
    };

    void buildMainMenu();
    void buildSettingsPage();
    void buildPausePage();
    void applyStyle();
    void openSettings();
    void closeSettings();
    void applySettings();
    void changeScale(float delta);
    void changeSpinSpeed(float delta);
    void changeLanguage(const std::string& code);
    void restoreLanguagePreview();
    void updateLanguageButtons();
    void updateBindingButtons();
    void beginCapture(CaptureAction action);
    void assignKey(NE::Key key);
    void cancelCapture();

    // Применённые настройки: меню только читает их и работает с черновиком.
    const Settings& settings_;
    const Controls& controls_;
    const UiResources& resources_;
    const NE::Localization& localization_;
    MenuCallbacks callbacks_;
    bool vsyncAvailable_ = false;

    UI::Context gui_;
    std::shared_ptr<UI::Screen> mainScreen_;
    std::shared_ptr<UI::Screen> settingsScreen_;
    std::shared_ptr<UI::Screen> pauseScreen_;

    // Главное меню
    std::shared_ptr<UI::Label> mainTitle_;
    std::shared_ptr<UI::Button> mainStartButton_;
    std::shared_ptr<UI::Button> mainSettingsButton_;
    std::shared_ptr<UI::Button> mainExitButton_;

    // Пауза
    std::shared_ptr<UI::Label> pauseTitle_;
    std::shared_ptr<UI::Button> pauseResumeButton_;
    std::shared_ptr<UI::Button> pauseSettingsButton_;
    std::shared_ptr<UI::Button> pauseMainMenuButton_;

    // Настройки
    std::shared_ptr<UI::Label> settingsTitle_;
    std::shared_ptr<UI::Label> settingsLanguageLabel_;
    std::shared_ptr<UI::Button> languageRu_;
    std::shared_ptr<UI::Button> languageEn_;
    std::shared_ptr<UI::Label> settingsScaleLabel_;
    std::shared_ptr<UI::NumericIndicator> scaleValue_;
    std::shared_ptr<UI::Label> settingsSpinSpeedLabel_;
    std::shared_ptr<UI::NumericIndicator> spinSpeedValue_;
    std::shared_ptr<UI::Label> settingsControlsLabel_;
    std::shared_ptr<UI::Button> resetBindingButton_;
    std::shared_ptr<UI::Button> orbitBindingButton_;
    std::shared_ptr<UI::Checkbox> vsync_;
    std::shared_ptr<UI::Checkbox> images_;
    std::shared_ptr<UI::Checkbox> font_;
    std::shared_ptr<UI::Checkbox> textFiltering_;
    std::shared_ptr<UI::Button> applyButton_;
    std::shared_ptr<UI::Button> cancelButton_;

    UiElements elements_;
    std::vector<Panel> panels_;
    std::vector<UI::Subscription> subscriptions_;

    Settings draft_;
    Controls draftControls_;
    CaptureAction captureAction_ = CaptureAction::None;
    bool paused_ = false;
    bool settingsFromPause_ = false;
};
}
