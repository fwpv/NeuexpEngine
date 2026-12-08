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
    // Немедленно переключает язык и сохраняет выбор; при ошибке откатывает его.
    std::function<bool(const std::string&, std::string&)> setLanguage;
    std::function<void(const std::string&)> showMessage;
};

// Экраны меню, настроек и паузы. Класс владеет своим GUI-контекстом,
// ведёт черновик настроек и сообщает приложению о действиях пользователя
// через MenuCallbacks.
class Menu
{
public:
    Menu(Settings& settings, Controls& controls, const UiResources& resources,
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
    // Обновляет подписи без пересоздания экранов.
    void retranslate();

private:
    // Панель экрана и её исходный логический размер:
    // окно может уменьшить панель при изменении размера.
    struct Panel
    {
        std::shared_ptr<UI::Container> element;
        NE::Size2 designSize;
    };

    struct LabelTarget
    {
        std::shared_ptr<UI::Label> element;
        std::string key;
    };

    struct ButtonTarget
    {
        std::shared_ptr<UI::Button> element;
        std::string key;
    };

    struct CheckboxTarget
    {
        std::shared_ptr<UI::Checkbox> element;
        std::string key;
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
    // Строка настройки: подпись, кнопки «-»/«+» и значение между ними.
    void buildValueRow(const std::shared_ptr<UI::Container>& panel, std::string titleKey,
        std::shared_ptr<UI::NumericIndicator>& value, const std::function<void(float)>& change);
    void applyStyle();
    void openSettings();
    void closeSettings();
    void applySettings();
    void changeScale(float delta);
    void changeSpinSpeed(float delta);
    void changeLanguage(const std::string& code);
    void updateLanguageButtons();
    void updateBindingButtons();
    void beginCapture(CaptureAction action);
    void assignKey(NE::Key key);
    void cancelCapture();

    std::shared_ptr<UI::Label> makeLabel(const std::shared_ptr<UI::Container>& parent,
        const UI::Placement& placement, std::string key);
    // Кнопка с подписью из таблицы переводов.
    std::shared_ptr<UI::Button> makeButton(const std::shared_ptr<UI::Container>& parent,
        const UI::Placement& placement, std::string key, std::function<void()> onClick);
    // Кнопка с постоянной подписью, не зависящей от языка («-», «+»).
    std::shared_ptr<UI::Button> makeSymbolButton(const std::shared_ptr<UI::Container>& parent,
        const UI::Placement& placement, std::string text, std::function<void()> onClick);
    std::shared_ptr<UI::Checkbox> makeCheckbox(const std::shared_ptr<UI::Container>& parent,
        const UI::Placement& placement, std::string key, std::function<void(bool)> onChanged);

    std::shared_ptr<UI::Container> panel(const std::shared_ptr<UI::Screen>& page,
        NE::Size2 designSize);

    Settings& settings_;
    Controls& controls_;
    const UiResources& resources_;
    const NE::Localization& localization_;
    MenuCallbacks callbacks_;
    bool vsyncAvailable_ = false;

    UI::Context gui_;
    std::shared_ptr<UI::Screen> mainScreen_;
    std::shared_ptr<UI::Screen> settingsScreen_;
    std::shared_ptr<UI::Screen> pauseScreen_;
    std::shared_ptr<UI::NumericIndicator> scaleValue_;
    std::shared_ptr<UI::NumericIndicator> spinSpeedValue_;
    std::shared_ptr<UI::Checkbox> vsync_;
    std::shared_ptr<UI::Checkbox> images_;
    std::shared_ptr<UI::Checkbox> font_;
    std::shared_ptr<UI::Checkbox> textFiltering_;
    std::shared_ptr<UI::Button> languageRu_;
    std::shared_ptr<UI::Button> languageEn_;
    std::shared_ptr<UI::Button> resetBindingButton_;
    std::shared_ptr<UI::Button> orbitBindingButton_;
    UiElements elements_;
    std::vector<LabelTarget> labelTargets_;
    std::vector<ButtonTarget> buttonTargets_;
    std::vector<CheckboxTarget> checkboxTargets_;
    std::vector<Panel> panels_;
    std::vector<UI::Subscription> subscriptions_;

    Settings draft_;
    Controls draftControls_;
    CaptureAction captureAction_ = CaptureAction::None;
    bool paused_ = false;
    bool settingsFromPause_ = false;
};
}
