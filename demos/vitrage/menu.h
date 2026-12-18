#pragma once

#include "app/input.h"
#include "assets.h"
#include "core/camera.h"
#include "graphics/renderer.h"
#include "graphics/ui_view.h"
#include "gui/context.h"
#include "level.h"
#include "localization/localization.h"
#include "profile.h"
#include "text.h"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Vitrage
{
struct LevelResultView
{
    int levelScore = 0;
    int clearBonus = 0;
    int bestScore = 0;
    bool newRecord = false;
    bool campaignComplete = false;
    bool saveFailed = false;
};

struct MenuCallbacks
{
    std::function<void()> startCampaign;
    std::function<void(int)> startLevel;
    std::function<void()> resumeGame;
    std::function<void()> restartLevel;
    std::function<void()> nextLevel;
    std::function<void()> retryLevel;
    std::function<void()> toMainMenu;
    std::function<void()> exitApplication;
    // Проверяет и сохраняет настройки, применяет VSync, громкость и тряску.
    std::function<bool(const Settings&, std::string&)> applySettings;
    // Показывает язык в интерфейсе без записи профиля.
    std::function<bool(const std::string&, std::string&)> previewLanguage;
    // Применяет громкость звука в интерфейсе без записи профиля.
    std::function<void(int)> previewVolume;
    // Применяет фильтрацию текстур в интерфейсе и сцене без записи профиля.
    std::function<void(bool)> previewTextureFiltering;
    std::function<void(const std::string&)> showMessage;
    std::function<void()> uiClick;
};

// Экраны меню, выбора уровня, настроек, паузы и итогов. Класс владеет
// GUI-контекстом, черновиком настроек и сообщает о действиях через callbacks.
class Menu
{
public:
    Menu(const Assets& assets, const NeuexpEngine::Localization& localization, const Profile& profile,
        bool vsyncAvailable, bool profileWritable, MenuCallbacks callbacks);

    void build();
    bool setViewport(const NeuexpEngine::Viewport& viewport, float scale);
    void handle(const NeuexpEngine::Event& event);
    bool draw(NeuexpEngine::Renderer2D& renderer, NeuexpEngine::ResourceError& error);

    void showMain();
    void showPause(const std::string& levelKey);
    void showLevelSelect();
    void showLevelClear(const LevelResultView& result, const std::string& levelKey);
    void showGameOver(const LevelResultView& result, const std::string& levelKey);

    bool needsDim() const;
    bool drawBackground(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::UiView& hudView,
        float realTime, NeuexpEngine::ResourceError& error);
    void drawShade(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::UiView& hudView, float alpha) const;

private:
    enum class ResultMode
    {
        Cleared,
        FinalVictory,
        Lost
    };

    void buildMainScreen();
    void buildLevelSelectScreen();
    void buildSettingsScreen();
    void buildPauseScreen();
    void buildResultScreen();
    void styleAll();
    void retranslate();
    void applyTextFilter(bool enabled);
    void resetSettingsDraft();
    void openSettings();
    void cancelSettings();
    void applySettings();
    void changeLanguage(const std::string& code);
    void changeVolume(int delta);
    void updateLanguageButtons();
    void updateVolumeLabel();
    void refreshMainText();
    void refreshLevelButtons();
    void refreshPauseText();
    void refreshResultText();
    void refreshSettingsInfo();

    const Assets& assetStore;
    const NeuexpEngine::Localization& localizationRef;
    const Profile& profile;
    MenuCallbacks callbackSet;
    bool vsyncSupported = false;
    bool canSaveProfile = true;

    NeuexpEngine::Gui::Context gui;
    std::shared_ptr<NeuexpEngine::Gui::Screen> mainScreen;
    std::shared_ptr<NeuexpEngine::Gui::Screen> levelScreen;
    std::shared_ptr<NeuexpEngine::Gui::Screen> settingsScreen;
    std::shared_ptr<NeuexpEngine::Gui::Screen> pauseScreen;
    std::shared_ptr<NeuexpEngine::Gui::Screen> resultScreen;
    std::vector<std::shared_ptr<NeuexpEngine::Gui::Container>> frames;

    // Главное меню.
    std::shared_ptr<NeuexpEngine::Gui::Container> mainPanel;
    std::shared_ptr<NeuexpEngine::Gui::Label> mainHeading;
    std::shared_ptr<NeuexpEngine::Gui::Button> playButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> levelsButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> mainSettingsButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> exitButton;
    std::shared_ptr<NeuexpEngine::Gui::Label> progressLabel;

    // Выбор уровня.
    std::shared_ptr<NeuexpEngine::Gui::Container> levelPanel;
    std::shared_ptr<NeuexpEngine::Gui::Label> levelTitle;
    std::array<std::shared_ptr<NeuexpEngine::Gui::Button>, LevelCount> levelButtons;
    std::shared_ptr<NeuexpEngine::Gui::Button> levelsBackButton;

    // Настройки.
    std::shared_ptr<NeuexpEngine::Gui::Container> settingsPanel;
    std::shared_ptr<NeuexpEngine::Gui::Label> settingsTitle;
    std::shared_ptr<NeuexpEngine::Gui::Label> languageLabel;
    std::shared_ptr<NeuexpEngine::Gui::Button> languageRu;
    std::shared_ptr<NeuexpEngine::Gui::Button> languageEn;
    std::shared_ptr<NeuexpEngine::Gui::Label> soundLabel;
    std::shared_ptr<NeuexpEngine::Gui::Button> volumeMinus;
    std::shared_ptr<NeuexpEngine::Gui::Label> volumeValue;
    std::shared_ptr<NeuexpEngine::Gui::Button> volumePlus;
    std::shared_ptr<NeuexpEngine::Gui::Checkbox> vsyncCheck;
    std::shared_ptr<NeuexpEngine::Gui::Checkbox> shakeCheck;
    std::shared_ptr<NeuexpEngine::Gui::Checkbox> textureCheck;
    std::shared_ptr<NeuexpEngine::Gui::Button> saveSettingsButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> settingsBackButton;
    std::shared_ptr<NeuexpEngine::Gui::Label> settingsInfo;

    // Пауза.
    std::shared_ptr<NeuexpEngine::Gui::Container> pausePanel;
    std::shared_ptr<NeuexpEngine::Gui::Label> pauseTitle;
    std::shared_ptr<NeuexpEngine::Gui::Label> pauseSubtitle;
    std::shared_ptr<NeuexpEngine::Gui::Button> resumeButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> restartButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> pauseSettingsButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> pauseMainMenuButton;

    // Итоги уровня и поражение.
    std::shared_ptr<NeuexpEngine::Gui::Container> resultPanel;
    std::shared_ptr<NeuexpEngine::Gui::Label> resultTitle;
    std::shared_ptr<NeuexpEngine::Gui::Label> resultSubtitle;
    std::shared_ptr<NeuexpEngine::Gui::Label> resultStats;
    std::shared_ptr<NeuexpEngine::Gui::Button> resultPrimary;
    std::shared_ptr<NeuexpEngine::Gui::Button> resultSecondary;

    std::vector<NeuexpEngine::Gui::Subscription> subs;
    std::vector<std::shared_ptr<NeuexpEngine::Gui::Element>> textElements;

    NeuexpEngine::TextureFilter textFilter = NeuexpEngine::TextureFilter::Nearest;
    TextLabel kicker;
    TextLabel title;
    TextLabel tagline;
    TextLabel description;
    Settings draft;
    bool settingsFromPause = false;
    std::string settingsNotice;
    std::string pauseLevelKey;
    std::string resultLevelKey;
    LevelResultView lastResult;
    ResultMode resultMode = ResultMode::Cleared;
};
}
