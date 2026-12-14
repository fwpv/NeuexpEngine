#pragma once

#include "profile.h"
#include "resources.h"

#include "app/input.h"
#include "core/camera.h"
#include "graphics/renderer.h"
#include "gui/context.h"
#include "localization/localization.h"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Vitrage
{
struct LevelResultView
{
    int levelNumber = 1;
    int levelScore = 0;
    int clearBonus = 0;
    int bestScore = 0;
    bool newRecord = false;
    bool campaignComplete = false;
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
    // РџСЂРѕРІРµСЂСЏРµС‚ Рё СЃРѕС…СЂР°РЅСЏРµС‚ РЅР°СЃС‚СЂРѕР№РєРё, РїСЂРёРјРµРЅСЏРµС‚ VSync, РіСЂРѕРјРєРѕСЃС‚СЊ Рё С‚СЂСЏСЃРєСѓ.
    std::function<bool(const Settings&, std::string&)> applySettings;
    // РџРѕРєР°Р·С‹РІР°РµС‚ СЏР·С‹Рє РІ РёРЅС‚РµСЂС„РµР№СЃРµ Р±РµР· Р·Р°РїРёСЃРё РїСЂРѕС„РёР»СЏ.
    std::function<bool(const std::string&, std::string&)> previewLanguage;
    std::function<void(const std::string&)> showMessage;
    std::function<void()> uiClick;
};

// Р­РєСЂР°РЅС‹ РјРµРЅСЋ, РІС‹Р±РѕСЂР° СѓСЂРѕРІРЅСЏ, РЅР°СЃС‚СЂРѕРµРє, РїР°СѓР·С‹ Рё РёС‚РѕРіРѕРІ. РљР»Р°СЃСЃ РІР»Р°РґРµРµС‚
// GUI-РєРѕРЅС‚РµРєСЃС‚РѕРј, С‡РµСЂРЅРѕРІРёРєРѕРј РЅР°СЃС‚СЂРѕРµРє Рё СЃРѕРѕР±С‰Р°РµС‚ Рѕ РґРµР№СЃС‚РІРёСЏС… С‡РµСЂРµР· callbacks.
class Menu
{
public:
    Menu(const Assets& assets, const NeuexpEngine::Localization& localization, const Settings& settings,
        bool vsyncAvailable, bool profileWritable, MenuCallbacks callbacks);

    void build();
    bool setViewport(const NeuexpEngine::Viewport& viewport, float scale);
    void handle(const NeuexpEngine::Event& event);
    bool draw(NeuexpEngine::Renderer2D& renderer, NeuexpEngine::ResourceError& error);

    void setProgress(const Progress& progress);
    void setProfileWritable(bool writable);
    void setAppliedSettings(const Settings& settings);
    void retranslate();

    void showMain();
    void showPause(const std::string& levelName);
    void showLevelSelect();
    void showLevelClear(const LevelResultView& result, const std::string& levelName);
    void showGameOver(const LevelResultView& result, const std::string& levelName);

    bool needsDim() const;
    bool settingsOpen() const;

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
    void stylePanel(NeuexpEngine::Gui::Container& panel) const;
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
    void click();

    const Assets& assetStore;
    const NeuexpEngine::Localization& localizationRef;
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
    std::shared_ptr<NeuexpEngine::Gui::Container> mainFrame;
    std::shared_ptr<NeuexpEngine::Gui::Container> levelFrame;
    std::shared_ptr<NeuexpEngine::Gui::Container> settingsFrame;
    std::shared_ptr<NeuexpEngine::Gui::Container> pauseFrame;
    std::shared_ptr<NeuexpEngine::Gui::Container> resultFrame;

    // Р“Р»Р°РІРЅРѕРµ РјРµРЅСЋ.
    std::shared_ptr<NeuexpEngine::Gui::Container> mainPanel;
    std::shared_ptr<NeuexpEngine::Gui::Label> mainHeading;
    std::shared_ptr<NeuexpEngine::Gui::Button> playButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> levelsButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> mainSettingsButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> exitButton;
    std::shared_ptr<NeuexpEngine::Gui::Label> progressLabel;

    // Р’С‹Р±РѕСЂ СѓСЂРѕРІРЅСЏ.
    std::shared_ptr<NeuexpEngine::Gui::Container> levelPanel;
    std::shared_ptr<NeuexpEngine::Gui::Label> levelTitle;
    std::array<std::shared_ptr<NeuexpEngine::Gui::Button>, LevelCount> levelButtons;
    std::shared_ptr<NeuexpEngine::Gui::Button> levelsBackButton;

    // РќР°СЃС‚СЂРѕР№РєРё.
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
    std::shared_ptr<NeuexpEngine::Gui::Button> saveSettingsButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> settingsBackButton;
    std::shared_ptr<NeuexpEngine::Gui::Label> settingsInfo;

    // РџР°СѓР·Р°.
    std::shared_ptr<NeuexpEngine::Gui::Container> pausePanel;
    std::shared_ptr<NeuexpEngine::Gui::Label> pauseTitle;
    std::shared_ptr<NeuexpEngine::Gui::Label> pauseSubtitle;
    std::shared_ptr<NeuexpEngine::Gui::Button> resumeButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> restartButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> pauseSettingsButton;
    std::shared_ptr<NeuexpEngine::Gui::Button> pauseMainMenuButton;

    // РС‚РѕРіРё СѓСЂРѕРІРЅСЏ Рё РїРѕСЂР°Р¶РµРЅРёРµ.
    std::shared_ptr<NeuexpEngine::Gui::Container> resultPanel;
    std::shared_ptr<NeuexpEngine::Gui::Label> resultTitle;
    std::shared_ptr<NeuexpEngine::Gui::Label> resultSubtitle;
    std::shared_ptr<NeuexpEngine::Gui::Label> resultStats;
    std::shared_ptr<NeuexpEngine::Gui::Button> resultPrimary;
    std::shared_ptr<NeuexpEngine::Gui::Button> resultSecondary;

    std::vector<NeuexpEngine::Gui::Subscription> subscriptions;
    std::vector<std::shared_ptr<NeuexpEngine::Gui::Element>> textElements;

    Settings appliedSettings;
    Settings draft;
    Progress progress;
    bool settingsFromPause = false;
    std::string settingsNotice;
    std::string pauseLevelName;
    std::string resultLevelName;
    LevelResultView lastResult;
    ResultMode resultMode = ResultMode::Cleared;
};
}
