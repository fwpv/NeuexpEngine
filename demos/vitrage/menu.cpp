#include "menu.h"

#include "level.h"
#include "widgets.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Vitrage
{
namespace UI = NeuexpEngine::Gui;
namespace NE = NeuexpEngine;

namespace
{
constexpr NE::Color TextMain{Theme::Ink};
constexpr NE::Color TextSoft{Theme::InkSoft};
constexpr NE::Color Accent{Theme::Vermilion};
constexpr NE::Color ErrorWarm{0.660F, 0.140F, 0.110F, 1};

std::shared_ptr<UI::Screen> makeScreen(std::vector<std::shared_ptr<UI::Container>>& frames,
    std::shared_ptr<UI::Container>& frame)
{
    auto screen = std::make_shared<UI::Screen>();
    frame = std::make_shared<UI::Container>();
    frame->setPlacement(UI::Placement::sized(NE::Size2{ReferenceWidth, ReferenceHeight}));
    frame->layout() = UI::Layout{UI::Flow::Manual, 0, 0, UI::Align::Start};
    screen->add(frame);
    frames.push_back(frame);
    return screen;
}

std::shared_ptr<MenuPanel> makePanel(const std::shared_ptr<UI::Container>& frame,
    NE::Size2 size, NE::Vector2 offset, float padding, float spacing)
{
    auto panel = std::make_shared<MenuPanel>();
    panel->setPlacement(UI::Placement::sized(size, offset));
    panel->layout() = UI::Layout{UI::Flow::Column, padding, spacing, UI::Align::Center};
    panel->setPointerPolicy(UI::PointerPolicy::Block);
    frame->add(panel);
    return panel;
}
}

Menu::Menu(const Assets& assets, const NE::Localization& localization, const Settings& settings,
    bool vsyncAvailable, bool profileWritable, MenuCallbacks callbacks)
    : assetStore(assets)
    , localizationRef(localization)
    , callbackSet(std::move(callbacks))
    , vsyncSupported(vsyncAvailable)
    , canSaveProfile(profileWritable)
    , appliedSettings(settings)
    , draft(settings)
{
    assert(callbackSet.startCampaign);
    assert(callbackSet.startLevel);
    assert(callbackSet.resumeGame);
    assert(callbackSet.restartLevel);
    assert(callbackSet.nextLevel);
    assert(callbackSet.retryLevel);
    assert(callbackSet.toMainMenu);
    assert(callbackSet.exitApplication);
    assert(callbackSet.applySettings);
    assert(callbackSet.previewLanguage);
    assert(callbackSet.previewVolume);
    assert(callbackSet.previewTextureFiltering);
    assert(callbackSet.showMessage);
    assert(callbackSet.uiClick);
}

void Menu::build()
{
    textElements.clear();
    buildMainScreen();
    buildLevelSelectScreen();
    buildSettingsScreen();
    buildPauseScreen();
    buildResultScreen();
    styleAll();
    // Текст подписей заполняется только в retranslate(), поэтому он нужен сразу после построения экранов.
    retranslate();
    gui.setScreen(mainScreen);
}

void Menu::applyTextFilter(bool enabled)
{
    const NE::TextureFilter filter = enabled ? NE::TextureFilter::Linear : NE::TextureFilter::Nearest;
    for (const std::shared_ptr<UI::Element>& element : textElements) {
        element->style().textFilter = filter;
    }
}

void Menu::styleAll()
{
    UI::Style panelStyle;
    panelStyle.background = NE::Color{Theme::Paper.red, Theme::Paper.green, Theme::Paper.blue, 0.97F};
    panelStyle.pressed = Theme::PaperShade;
    panelStyle.border = Theme::Ink;
    panelStyle.accent = Theme::Vermilion;

    UI::Style labelStyle;
    labelStyle.font = assetStore.bodyFont;
    labelStyle.foreground = TextMain;
    labelStyle.textAlignment = NE::TextAlignment::Center;
    labelStyle.padding = 4;

    UI::Style titleStyle = labelStyle;
    titleStyle.font = assetStore.titleFont;

    UI::Style softLabelStyle = labelStyle;
    softLabelStyle.foreground = TextSoft;

    UI::Style softSmallLabelStyle = softLabelStyle;
    softSmallLabelStyle.font = assetStore.smallFont;

    UI::Style accentLabelStyle = labelStyle;
    accentLabelStyle.foreground = Accent;

    UI::Style leftLabelStyle = labelStyle;
    leftLabelStyle.textAlignment = NE::TextAlignment::Left;

    UI::Style buttonStyle = labelStyle;
    buttonStyle.padding = 8;
    buttonStyle.images = assetStore.skin.wideButton;

    UI::Style smallButtonStyle = buttonStyle;
    smallButtonStyle.images = assetStore.skin.smallButton;

    UI::Style levelButtonStyle = buttonStyle;
    levelButtonStyle.font = assetStore.smallFont;
    levelButtonStyle.padding = 4;

    UI::Style checkboxStyle = labelStyle;
    checkboxStyle.textAlignment = NE::TextAlignment::Left;
    checkboxStyle.padding = 6;
    checkboxStyle.images = assetStore.skin.checkOff;
    checkboxStyle.checkedImages = assetStore.skin.checkOn;

    for (const std::shared_ptr<UI::Container>& frame : frames) {
        frame->style() = panelStyle;
    }
    mainPanel->style() = panelStyle;
    levelPanel->style() = panelStyle;
    settingsPanel->style() = panelStyle;
    pausePanel->style() = panelStyle;
    resultPanel->style() = panelStyle;

    mainHeading->style() = accentLabelStyle;
    progressLabel->style() = softSmallLabelStyle;
    playButton->style() = buttonStyle;
    levelsButton->style() = buttonStyle;
    mainSettingsButton->style() = buttonStyle;
    exitButton->style() = buttonStyle;

    levelTitle->style() = titleStyle;
    for (const auto& levelButton : levelButtons) {
        levelButton->style() = levelButtonStyle;
    }
    levelsBackButton->style() = buttonStyle;

    settingsTitle->style() = titleStyle;
    languageLabel->style() = leftLabelStyle;
    soundLabel->style() = leftLabelStyle;
    volumeValue->style() = accentLabelStyle;
    languageRu->style() = buttonStyle;
    languageEn->style() = buttonStyle;
    volumeMinus->style() = smallButtonStyle;
    volumePlus->style() = smallButtonStyle;
    saveSettingsButton->style() = buttonStyle;
    settingsBackButton->style() = buttonStyle;
    vsyncCheck->style() = checkboxStyle;
    shakeCheck->style() = checkboxStyle;
    textureCheck->style() = checkboxStyle;
    settingsInfo->style() = softSmallLabelStyle;

    pauseTitle->style() = titleStyle;
    pauseSubtitle->style() = softLabelStyle;
    resumeButton->style() = buttonStyle;
    restartButton->style() = buttonStyle;
    pauseSettingsButton->style() = buttonStyle;
    pauseMainMenuButton->style() = buttonStyle;

    resultTitle->style() = titleStyle;
    resultSubtitle->style() = accentLabelStyle;
    resultStats->style() = softSmallLabelStyle;
    resultPrimary->style() = buttonStyle;
    resultSecondary->style() = buttonStyle;
    applyTextFilter(appliedSettings.textureFiltering);
}

void Menu::buildMainScreen()
{
    std::shared_ptr<UI::Container> frame;
    mainScreen = makeScreen(frames, frame);
    mainPanel = makePanel(frame, NE::Size2{404, 456}, NE::Vector2{762, 132}, 28, 12);

    const NE::Size2 image = assetStore.skin.wideButton[0].size;
    const NE::Size2 buttonSize{320.0F, 320.0F * image.height / image.width};

    mainHeading = mainPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{330, 26}));
    textElements.push_back(mainHeading);
    playButton = mainPanel->addButton(UI::Placement::horizontalCenter(buttonSize));
    textElements.push_back(playButton);
    levelsButton = mainPanel->addButton(UI::Placement::horizontalCenter(buttonSize));
    textElements.push_back(levelsButton);
    mainSettingsButton = mainPanel->addButton(UI::Placement::horizontalCenter(buttonSize));
    textElements.push_back(mainSettingsButton);
    exitButton = mainPanel->addButton(UI::Placement::horizontalCenter(buttonSize));
    textElements.push_back(exitButton);
    progressLabel = mainPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{330, 36}));
    textElements.push_back(progressLabel);

    subscriptions.push_back(playButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        callbackSet.startCampaign();
    }));
    subscriptions.push_back(levelsButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        showLevelSelect();
    }));
    subscriptions.push_back(mainSettingsButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        openSettings();
    }));
    subscriptions.push_back(exitButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        callbackSet.exitApplication();
    }));
}

void Menu::buildLevelSelectScreen()
{
    std::shared_ptr<UI::Container> frame;
    levelScreen = makeScreen(frames, frame);
    levelPanel = makePanel(frame, NE::Size2{900, 610}, NE::Vector2{190, 55}, 24, 12);

    const NE::Size2 image = assetStore.skin.wideButton[0].size;
    const NE::Size2 buttonSize{230.0F, 230.0F * image.height / image.width};

    levelTitle = levelPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{760, 50}));
    textElements.push_back(levelTitle);
    auto grid = levelPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{750, 398}));
    grid->layout() = UI::Layout{UI::Flow::Manual, 0, 0, UI::Align::Start};
    for (int index = 0; index < LevelCount; ++index) {
        const int column = index % 2;
        const int row = index / 2;
        levelButtons[static_cast<std::size_t>(index)] = grid->addButton(
            UI::Placement::sized(NE::Size2{360, 70}, NE::Vector2{static_cast<float>(column) * 390.0F,
                static_cast<float>(row) * 82.0F}));
        textElements.push_back(levelButtons[static_cast<std::size_t>(index)]);
        subscriptions.push_back(levelButtons[static_cast<std::size_t>(index)]->subscribe(
            UI::EventType::Click, [this, index] {
            callbackSet.uiClick();
            callbackSet.startLevel(index + 1);
        }));
    }
    levelsBackButton = levelPanel->addButton(UI::Placement::horizontalCenter(buttonSize));
    textElements.push_back(levelsBackButton);
    subscriptions.push_back(levelsBackButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        showMain();
    }));
}

void Menu::buildSettingsScreen()
{
    std::shared_ptr<UI::Container> frame;
    settingsScreen = makeScreen(frames, frame);
    settingsPanel = makePanel(frame, NE::Size2{740, 540}, NE::Vector2{270, 90}, 24, 8);

    const NE::Size2 wideImage = assetStore.skin.wideButton[0].size;
    const NE::Size2 smallImage = assetStore.skin.smallButton[0].size;
    const NE::Size2 languageButtonSize{170.0F, 170.0F * wideImage.height / wideImage.width};
    const NE::Size2 volumeButtonSize{72.0F, 72.0F * smallImage.height / smallImage.width};
    const NE::Size2 actionButtonSize{220.0F, 220.0F * wideImage.height / wideImage.width};

    settingsTitle = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{660, 50}));
    textElements.push_back(settingsTitle);

    languageLabel = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{672, 24}));
    textElements.push_back(languageLabel);
    auto languageRow = settingsPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{360, 34}));
    languageRow->layout() = UI::Layout{UI::Flow::Row, 0, 12, UI::Align::Center};
    languageRu = languageRow->addButton(UI::Placement::horizontalCenter(languageButtonSize));
    textElements.push_back(languageRu);
    languageEn = languageRow->addButton(UI::Placement::horizontalCenter(languageButtonSize));
    textElements.push_back(languageEn);

    soundLabel = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{672, 24}));
    textElements.push_back(soundLabel);
    auto soundRow = settingsPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{300, 42}));
    soundRow->layout() = UI::Layout{UI::Flow::Row, 0, 12, UI::Align::Center};
    volumeMinus = soundRow->addButton(UI::Placement::horizontalCenter(volumeButtonSize), "-");
    textElements.push_back(volumeMinus);
    volumeValue = soundRow->addLabel(UI::Placement::horizontalCenter(NE::Size2{96, 42}));
    textElements.push_back(volumeValue);
    volumePlus = soundRow->addButton(UI::Placement::horizontalCenter(volumeButtonSize), "+");
    textElements.push_back(volumePlus);

    vsyncCheck = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{680, 30}));
    textElements.push_back(vsyncCheck);
    shakeCheck = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{680, 30}));
    textElements.push_back(shakeCheck);
    textureCheck = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{680, 30}));
    textElements.push_back(textureCheck);

    auto actionRow = settingsPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{480, 46}));
    actionRow->layout() = UI::Layout{UI::Flow::Row, 0, 12, UI::Align::Center};
    saveSettingsButton = actionRow->addButton(UI::Placement::horizontalCenter(actionButtonSize));
    textElements.push_back(saveSettingsButton);
    settingsBackButton = actionRow->addButton(UI::Placement::horizontalCenter(actionButtonSize));
    textElements.push_back(settingsBackButton);
    settingsInfo = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{680, 96}));
    textElements.push_back(settingsInfo);

    subscriptions.push_back(languageRu->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        changeLanguage("ru");
    }));
    subscriptions.push_back(languageEn->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        changeLanguage("en");
    }));
    subscriptions.push_back(volumeMinus->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        changeVolume(-VolumeStep);
    }));
    subscriptions.push_back(volumePlus->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        changeVolume(VolumeStep);
    }));
    subscriptions.push_back(vsyncCheck->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft.vsync = event.checked;
    }));
    subscriptions.push_back(shakeCheck->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft.screenShake = event.checked;
    }));
    subscriptions.push_back(textureCheck->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft.textureFiltering = event.checked;
        callbackSet.previewTextureFiltering(event.checked);
        applyTextFilter(event.checked);
    }));
    subscriptions.push_back(saveSettingsButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        applySettings();
    }));
    subscriptions.push_back(settingsBackButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        cancelSettings();
    }));
}

void Menu::buildPauseScreen()
{
    std::shared_ptr<UI::Container> frame;
    pauseScreen = makeScreen(frames, frame);
    pausePanel = makePanel(frame, NE::Size2{380, 440}, NE::Vector2{450, 140}, 26, 12);

    const NE::Size2 image = assetStore.skin.wideButton[0].size;
    const NE::Size2 buttonSize{300.0F, 300.0F * image.height / image.width};

    pauseTitle = pausePanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{320, 50}));
    textElements.push_back(pauseTitle);
    pauseSubtitle = pausePanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{320, 24}));
    textElements.push_back(pauseSubtitle);
    resumeButton = pausePanel->addButton(UI::Placement::horizontalCenter(buttonSize));
    textElements.push_back(resumeButton);
    restartButton = pausePanel->addButton(UI::Placement::horizontalCenter(buttonSize));
    textElements.push_back(restartButton);
    pauseSettingsButton = pausePanel->addButton(UI::Placement::horizontalCenter(buttonSize));
    textElements.push_back(pauseSettingsButton);
    pauseMainMenuButton = pausePanel->addButton(UI::Placement::horizontalCenter(buttonSize));
    textElements.push_back(pauseMainMenuButton);

    subscriptions.push_back(resumeButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        callbackSet.resumeGame();
    }));
    subscriptions.push_back(restartButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        callbackSet.restartLevel();
    }));
    subscriptions.push_back(pauseSettingsButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        openSettings();
    }));
    subscriptions.push_back(pauseMainMenuButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        callbackSet.toMainMenu();
    }));
}

void Menu::buildResultScreen()
{
    std::shared_ptr<UI::Container> frame;
    resultScreen = makeScreen(frames, frame);
    resultPanel = makePanel(frame, NE::Size2{540, 404}, NE::Vector2{370, 158}, 28, 12);

    const NE::Size2 image = assetStore.skin.wideButton[0].size;
    const NE::Size2 buttonSize{300.0F, 300.0F * image.height / image.width};

    resultTitle = resultPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{480, 50}));
    textElements.push_back(resultTitle);
    resultSubtitle = resultPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{480, 24}));
    textElements.push_back(resultSubtitle);
    resultStats = resultPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{480, 96}));
    textElements.push_back(resultStats);
    resultPrimary = resultPanel->addButton(UI::Placement::horizontalCenter(buttonSize));
    textElements.push_back(resultPrimary);
    resultSecondary = resultPanel->addButton(UI::Placement::horizontalCenter(buttonSize));
    textElements.push_back(resultSecondary);

    subscriptions.push_back(resultPrimary->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        if (resultMode == ResultMode::Cleared) {
            callbackSet.nextLevel();
        } else if (resultMode == ResultMode::Lost) {
            callbackSet.retryLevel();
        } else {
            callbackSet.toMainMenu();
        }
    }));
    subscriptions.push_back(resultSecondary->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        callbackSet.toMainMenu();
    }));
}

bool Menu::setViewport(const NE::Viewport& viewport, float scale)
{
    if (viewport.width <= 0 || viewport.height <= 0) {
        return false;
    }
    if (!gui.setViewport(viewport, scale)) {
        return false;
    }
    const float logicalWidth = static_cast<float>(viewport.width) / scale;
    const float logicalHeight = static_cast<float>(viewport.height) / scale;
    const NE::Vector2 origin{std::max(0.0F, (logicalWidth - ReferenceWidth) * 0.5F),
        std::max(0.0F, (logicalHeight - ReferenceHeight) * 0.5F)};
    for (const std::shared_ptr<UI::Container>& frame : frames) {
        frame->setPlacement(UI::Placement::sized(NE::Size2{ReferenceWidth, ReferenceHeight}, origin));
    }
    // Глифы масштабируются плавно вместе с интерфейсом, но не мельче исходного
    // размера шрифта: при уменьшении окна текст остаётся в масштабе 1:1.
    const float textScale = std::max(1.0F, scale) / scale;
    for (const std::shared_ptr<UI::Element>& element : textElements) {
        element->style().textScale = textScale;
    }
    return true;
}

void Menu::handle(const NE::Event& event)
{
    if (gui.handle(event)) {
        return;
    }
    if (event.type != NE::EventType::KeyPressed || event.key != NE::Key::Escape || event.repeat) {
        return;
    }
    if (gui.screen() == settingsScreen) {
        cancelSettings();
    } else if (gui.screen() == levelScreen) {
        showMain();
    } else if (gui.screen() == pauseScreen) {
        callbackSet.resumeGame();
    } else if (gui.screen() == mainScreen) {
        callbackSet.exitApplication();
    }
}

bool Menu::draw(NE::Renderer2D& renderer, NE::ResourceError& error)
{
    return gui.draw(renderer, error);
}

bool Menu::needsDim() const
{
    return gui.screen() != mainScreen;
}

void Menu::setProgress(const Progress& progressValue)
{
    progress = progressValue;
    refreshMainText();
    refreshLevelButtons();
}

void Menu::setProfileWritable(bool writable)
{
    canSaveProfile = writable;
    refreshMainText();
}

void Menu::setAppliedSettings(const Settings& settings)
{
    appliedSettings = settings;
    applyTextFilter(appliedSettings.textureFiltering);
}

void Menu::showMain()
{
    refreshMainText();
    gui.setScreen(mainScreen);
}

void Menu::showPause(const std::string& levelKey)
{
    pauseLevelKey = levelKey;
    refreshPauseText();
    gui.setScreen(pauseScreen);
}

void Menu::showLevelSelect()
{
    refreshLevelButtons();
    gui.setScreen(levelScreen);
}

void Menu::showLevelClear(const LevelResultView& result, const std::string& levelKey)
{
    lastResult = result;
    resultLevelKey = levelKey;
    resultMode = result.campaignComplete ? ResultMode::FinalVictory : ResultMode::Cleared;
    refreshResultText();
    gui.setScreen(resultScreen);
}

void Menu::showGameOver(const LevelResultView& result, const std::string& levelKey)
{
    lastResult = result;
    resultLevelKey = levelKey;
    resultMode = ResultMode::Lost;
    refreshResultText();
    gui.setScreen(resultScreen);
}

void Menu::retranslate()
{
    refreshMainText();
    refreshLevelButtons();

    settingsTitle->setText(localizationRef.text("settings.title"));
    languageLabel->setText(localizationRef.text("settings.language"));
    languageRu->setText(localizationRef.text("language.ru"));
    languageEn->setText(localizationRef.text("language.en"));
    soundLabel->setText(localizationRef.text("settings.sound"));
    vsyncCheck->setText(localizationRef.text("settings.vsync"));
    shakeCheck->setText(localizationRef.text("settings.shake"));
    textureCheck->setText(localizationRef.text("settings.textureFilter"));
    saveSettingsButton->setText(localizationRef.text("settings.save"));
    settingsBackButton->setText(localizationRef.text("settings.back"));
    updateVolumeLabel();
    updateLanguageButtons();
    refreshSettingsInfo();

    refreshPauseText();
    refreshResultText();
}

void Menu::refreshMainText()
{
    mainHeading->setText(localizationRef.text("menu.heading"));
    playButton->setText(localizationRef.text("menu.play"));
    levelsButton->setText(localizationRef.text("menu.levels"));
    mainSettingsButton->setText(localizationRef.text("menu.settings"));
    exitButton->setText(localizationRef.text("menu.exit"));
    if (canSaveProfile) {
        progressLabel->setText(localizationRef.text("menu.progress") + ": "
            + std::to_string(progress.unlockedLevel) + " / " + std::to_string(LevelCount));
    } else {
        progressLabel->setText(localizationRef.text("menu.saveUnavailable"));
    }
}

void Menu::refreshLevelButtons()
{
    const std::string dash = "—";
    for (int index = 0; index < LevelCount; ++index) {
        const int level = index + 1;
        const bool unlocked = level <= progress.unlockedLevel;
        const std::string number = twoDigits(level);
        std::string caption;
        if (unlocked) {
            const std::string name = localizationRef.text(levelNameKey(level));
            const int best = progress.bestScores[static_cast<std::size_t>(index)];
            caption = number + "  " + name + "\n" + localizationRef.text("levels.best") + ": "
                + (best > 0 ? formatNumber(best) : dash);
        } else {
            caption = number + "  " + localizationRef.text("levels.locked") + "\n"
                + localizationRef.text("levels.lockHint") + " " + std::to_string(level - 1);
        }
        levelButtons[static_cast<std::size_t>(index)]->setText(std::move(caption));
        levelButtons[static_cast<std::size_t>(index)]->setEnabled(unlocked);
    }
    levelTitle->setText(localizationRef.text("levels.title"));
    levelsBackButton->setText(localizationRef.text("levels.back"));
}

void Menu::refreshPauseText()
{
    pauseTitle->setText(localizationRef.text("pause.title"));
    pauseSubtitle->setText(pauseLevelKey.empty() ? std::string{} : localizationRef.text(pauseLevelKey));
    resumeButton->setText(localizationRef.text("pause.resume"));
    restartButton->setText(localizationRef.text("pause.restart"));
    pauseSettingsButton->setText(localizationRef.text("pause.settings"));
    pauseMainMenuButton->setText(localizationRef.text("pause.mainMenu"));
}

void Menu::refreshResultText()
{
    const std::string levelLine = localizationRef.text("result.levelScore") + ": "
        + formatNumber(lastResult.levelScore);
    const std::string bonusLine = localizationRef.text("result.bonus") + ": +"
        + formatNumber(lastResult.clearBonus);
    const std::string bestLine = localizationRef.text("result.best") + ": "
        + formatNumber(lastResult.bestScore);
    const std::string recordLine = localizationRef.text("result.newRecord");
    const std::string subtitle = resultLevelKey.empty() ? std::string{} : localizationRef.text(resultLevelKey);

    if (resultMode == ResultMode::Lost) {
        resultTitle->setText(localizationRef.text("result.lost"));
        resultSubtitle->setText(subtitle);
        std::string stats = levelLine + "\n" + bestLine;
        if (lastResult.saveFailed) {
            stats += "\n" + localizationRef.text("menu.saveUnavailable");
        }
        resultStats->setText(std::move(stats));
        resultPrimary->setText(localizationRef.text("result.retry"));
        resultSecondary->setText(localizationRef.text("result.toMain"));
        resultSecondary->setVisible(true);
    } else {
        resultTitle->setText(localizationRef.text(resultMode == ResultMode::FinalVictory
            ? "result.victory" : "result.cleared"));
        resultSubtitle->setText(subtitle);
        std::string stats = levelLine + "\n" + bonusLine + "\n"
            + (lastResult.newRecord ? recordLine : bestLine);
        if (lastResult.saveFailed) {
            stats += "\n" + localizationRef.text("menu.saveUnavailable");
        }
        resultStats->setText(std::move(stats));
        resultSecondary->setText(localizationRef.text("result.toMain"));
        if (resultMode == ResultMode::FinalVictory) {
            resultPrimary->setText(localizationRef.text("result.toMain"));
            resultSecondary->setVisible(false);
        } else {
            resultPrimary->setText(localizationRef.text("result.next"));
            resultSecondary->setVisible(true);
        }
    }
}

void Menu::refreshSettingsInfo()
{
    if (settingsNotice.empty()) {
        settingsInfo->setText(localizationRef.text("settings.controlsHint"));
        settingsInfo->style().foreground = TextSoft;
    } else {
        settingsInfo->setText(settingsNotice);
        settingsInfo->style().foreground = ErrorWarm;
    }
}

void Menu::openSettings()
{
    draft = appliedSettings;
    if (!vsyncSupported) {
        draft.vsync = false;
    }
    settingsFromPause = gui.screen() == pauseScreen;
    settingsNotice.clear();
    vsyncCheck->setChecked(draft.vsync);
    shakeCheck->setChecked(draft.screenShake);
    textureCheck->setChecked(draft.textureFiltering);
    vsyncCheck->setEnabled(vsyncSupported);
    updateVolumeLabel();
    updateLanguageButtons();
    refreshSettingsInfo();
    gui.setScreen(settingsScreen);
}

void Menu::cancelSettings()
{
    draft = appliedSettings;
    std::string error;
    if (!callbackSet.previewLanguage(appliedSettings.language, error)) {
        callbackSet.showMessage(error);
    }
    callbackSet.previewVolume(appliedSettings.soundVolume);
    callbackSet.previewTextureFiltering(appliedSettings.textureFiltering);
    applyTextFilter(appliedSettings.textureFiltering);
    retranslate();
    gui.setScreen(settingsFromPause ? pauseScreen : mainScreen);
}

void Menu::applySettings()
{
    if (!vsyncSupported) {
        draft.vsync = false;
    }
    std::string error;
    if (!callbackSet.applySettings(draft, error)) {
        settingsNotice = error;
        applyTextFilter(appliedSettings.textureFiltering);
        retranslate();
        callbackSet.showMessage(error);
        return;
    }
    appliedSettings = draft;
    settingsNotice.clear();
    applyTextFilter(appliedSettings.textureFiltering);
    retranslate();
    gui.setScreen(settingsFromPause ? pauseScreen : mainScreen);
}

void Menu::changeLanguage(const std::string& code)
{
    if (draft.language == code) {
        return;
    }
    std::string error;
    if (!callbackSet.previewLanguage(code, error)) {
        settingsNotice = error;
        refreshSettingsInfo();
        callbackSet.showMessage(error);
        return;
    }
    draft.language = code;
    settingsNotice.clear();
    retranslate();
}

void Menu::changeVolume(int delta)
{
    draft.soundVolume = std::clamp(draft.soundVolume + delta, 0, 100);
    settingsNotice.clear();
    updateVolumeLabel();
    refreshSettingsInfo();
    callbackSet.previewVolume(draft.soundVolume);
}

void Menu::updateLanguageButtons()
{
    languageRu->setEnabled(draft.language != "ru");
    languageEn->setEnabled(draft.language != "en");
}

void Menu::updateVolumeLabel()
{
    volumeValue->setText(std::to_string(draft.soundVolume) + "%");
}
}
