#include "menu.h"

#include "level.h"
#include "widgets.h"

#include <algorithm>
#include <array>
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

NE::Size2 buttonSize(const Assets& assets, float width, bool small)
{
    const NE::Size2 image = (small ? assets.skin.smallButton : assets.skin.wideButton)[0].size;
    return NE::Size2{width, width * image.height / image.width};
}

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
}

void Menu::build()
{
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

void Menu::stylePanel(UI::Container& panel) const
{
    UI::Style& style = panel.style();
    style.background = NE::Color{Theme::Paper.red, Theme::Paper.green, Theme::Paper.blue, 0.97F};
    style.pressed = Theme::PaperShade;
    style.border = Theme::Ink;
    style.accent = Theme::Vermilion;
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
    textElements.clear();
    auto prepareText = [this](const std::shared_ptr<UI::Element>& element, const NE::BitmapFont& font,
        NE::Color color, NE::TextAlignment alignment, float padding) {
        UI::Style& style = element->style();
        style.font = font;
        style.foreground = color;
        style.textAlignment = alignment;
        style.padding = padding;
        style.images = {};
        style.checkedImages = {};
        textElements.push_back(element);
    };
    auto label = [&](const std::shared_ptr<UI::Label>& element, const NE::BitmapFont& font,
        NE::Color color, NE::TextAlignment alignment = NE::TextAlignment::Center) {
        prepareText(element, font, color, alignment, 4);
    };
    auto button = [&](const std::shared_ptr<UI::Button>& element, bool small = false) {
        prepareText(element, assetStore.bodyFont, TextMain, NE::TextAlignment::Center, 8);
        UI::Style& style = element->style();
        const std::array<NE::Sprite, 4>& images = small ? assetStore.skin.smallButton : assetStore.skin.wideButton;
        for (std::size_t index = 0; index < images.size(); ++index) {
            style.images[index] = images[index];
        }
    };
    auto checkbox = [&](const std::shared_ptr<UI::Checkbox>& element) {
        prepareText(element, assetStore.bodyFont, TextMain, NE::TextAlignment::Left, 6);
        UI::Style& style = element->style();
        for (std::size_t index = 0; index < 4; ++index) {
            style.images[index] = assetStore.skin.checkOff[index];
            style.checkedImages[index] = assetStore.skin.checkOn[index];
        }
    };

    for (const std::shared_ptr<UI::Container>& frame : frames) {
        stylePanel(*frame);
    }
    for (const auto& panel : {mainPanel, levelPanel, settingsPanel, pausePanel, resultPanel}) {
        stylePanel(*panel);
    }

    label(mainHeading, assetStore.bodyFont, Accent);
    label(progressLabel, assetStore.smallFont, TextSoft);
    button(playButton);
    button(levelsButton);
    button(mainSettingsButton);
    button(exitButton);

    label(levelTitle, assetStore.titleFont, TextMain);
    for (const auto& levelButton : levelButtons) {
        button(levelButton);
        levelButton->style().font = assetStore.smallFont;
        levelButton->style().padding = 4;
        levelButton->style().textAlignment = NE::TextAlignment::Center;
    }
    button(levelsBackButton);

    label(settingsTitle, assetStore.titleFont, TextMain);
    label(languageLabel, assetStore.bodyFont, TextMain, NE::TextAlignment::Left);
    label(soundLabel, assetStore.bodyFont, TextMain, NE::TextAlignment::Left);
    label(volumeValue, assetStore.bodyFont, Accent);
    button(languageRu);
    button(languageEn);
    button(volumeMinus, true);
    button(volumePlus, true);
    button(saveSettingsButton);
    button(settingsBackButton);
    checkbox(vsyncCheck);
    checkbox(shakeCheck);
    checkbox(textureCheck);
    label(settingsInfo, assetStore.smallFont, TextSoft);

    label(pauseTitle, assetStore.titleFont, TextMain);
    label(pauseSubtitle, assetStore.bodyFont, TextSoft);
    button(resumeButton);
    button(restartButton);
    button(pauseSettingsButton);
    button(pauseMainMenuButton);

    label(resultTitle, assetStore.titleFont, TextMain);
    label(resultSubtitle, assetStore.bodyFont, Accent);
    label(resultStats, assetStore.smallFont, TextSoft);
    button(resultPrimary);
    button(resultSecondary);
    applyTextFilter(appliedSettings.textureFiltering);
}

void Menu::buildMainScreen()
{
    std::shared_ptr<UI::Container> frame;
    mainScreen = makeScreen(frames, frame);
    mainPanel = makePanel(frame, NE::Size2{404, 456}, NE::Vector2{762, 132}, 28, 12);

    mainHeading = mainPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{330, 26}));
    playButton = mainPanel->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 320, false)));
    levelsButton = mainPanel->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 320, false)));
    mainSettingsButton = mainPanel->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 320, false)));
    exitButton = mainPanel->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 320, false)));
    progressLabel = mainPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{330, 36}));

    subscriptions.push_back(playButton->subscribe(UI::EventType::Click, [this] {
        click();
        callbackSet.startCampaign();
    }));
    subscriptions.push_back(levelsButton->subscribe(UI::EventType::Click, [this] {
        click();
        showLevelSelect();
    }));
    subscriptions.push_back(mainSettingsButton->subscribe(UI::EventType::Click, [this] {
        click();
        openSettings();
    }));
    subscriptions.push_back(exitButton->subscribe(UI::EventType::Click, [this] {
        click();
        callbackSet.exitApplication();
    }));
}

void Menu::buildLevelSelectScreen()
{
    std::shared_ptr<UI::Container> frame;
    levelScreen = makeScreen(frames, frame);
    levelPanel = makePanel(frame, NE::Size2{900, 610}, NE::Vector2{190, 55}, 24, 12);

    levelTitle = levelPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{760, 50}));
    auto grid = levelPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{750, 398}));
    grid->layout() = UI::Layout{UI::Flow::Manual, 0, 0, UI::Align::Start};
    for (int index = 0; index < LevelCount; ++index) {
        const int column = index % 2;
        const int row = index / 2;
        levelButtons[static_cast<std::size_t>(index)] = grid->addButton(
            UI::Placement::sized(NE::Size2{360, 70}, NE::Vector2{static_cast<float>(column) * 390.0F,
                static_cast<float>(row) * 82.0F}));
        subscriptions.push_back(levelButtons[static_cast<std::size_t>(index)]->subscribe(
            UI::EventType::Click, [this, index] {
            click();
            callbackSet.startLevel(index + 1);
        }));
    }
    levelsBackButton = levelPanel->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 230, false)));
    subscriptions.push_back(levelsBackButton->subscribe(UI::EventType::Click, [this] {
        click();
        showMain();
    }));
}

void Menu::buildSettingsScreen()
{
    std::shared_ptr<UI::Container> frame;
    settingsScreen = makeScreen(frames, frame);
    settingsPanel = makePanel(frame, NE::Size2{740, 540}, NE::Vector2{270, 90}, 24, 8);

    settingsTitle = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{660, 50}));

    languageLabel = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{672, 24}));
    auto languageRow = settingsPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{360, 34}));
    languageRow->layout() = UI::Layout{UI::Flow::Row, 0, 12, UI::Align::Center};
    languageRu = languageRow->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 170, false)));
    languageEn = languageRow->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 170, false)));

    soundLabel = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{672, 24}));
    auto soundRow = settingsPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{300, 42}));
    soundRow->layout() = UI::Layout{UI::Flow::Row, 0, 12, UI::Align::Center};
    volumeMinus = soundRow->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 72, true)), "-");
    volumeValue = soundRow->addLabel(UI::Placement::horizontalCenter(NE::Size2{96, 42}));
    volumePlus = soundRow->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 72, true)), "+");

    vsyncCheck = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{680, 30}));
    shakeCheck = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{680, 30}));
    textureCheck = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{680, 30}));

    auto actionRow = settingsPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{480, 46}));
    actionRow->layout() = UI::Layout{UI::Flow::Row, 0, 12, UI::Align::Center};
    saveSettingsButton = actionRow->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 220, false)));
    settingsBackButton = actionRow->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 220, false)));
    settingsInfo = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{680, 96}));

    subscriptions.push_back(languageRu->subscribe(UI::EventType::Click, [this] {
        click();
        changeLanguage("ru");
    }));
    subscriptions.push_back(languageEn->subscribe(UI::EventType::Click, [this] {
        click();
        changeLanguage("en");
    }));
    subscriptions.push_back(volumeMinus->subscribe(UI::EventType::Click, [this] {
        click();
        changeVolume(-VolumeStep);
    }));
    subscriptions.push_back(volumePlus->subscribe(UI::EventType::Click, [this] {
        click();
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
        click();
        applySettings();
    }));
    subscriptions.push_back(settingsBackButton->subscribe(UI::EventType::Click, [this] {
        click();
        cancelSettings();
    }));
}

void Menu::buildPauseScreen()
{
    std::shared_ptr<UI::Container> frame;
    pauseScreen = makeScreen(frames, frame);
    pausePanel = makePanel(frame, NE::Size2{380, 440}, NE::Vector2{450, 140}, 26, 12);

    pauseTitle = pausePanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{320, 50}));
    pauseSubtitle = pausePanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{320, 24}));
    resumeButton = pausePanel->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 300, false)));
    restartButton = pausePanel->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 300, false)));
    pauseSettingsButton = pausePanel->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 300, false)));
    pauseMainMenuButton = pausePanel->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 300, false)));

    subscriptions.push_back(resumeButton->subscribe(UI::EventType::Click, [this] {
        click();
        callbackSet.resumeGame();
    }));
    subscriptions.push_back(restartButton->subscribe(UI::EventType::Click, [this] {
        click();
        callbackSet.restartLevel();
    }));
    subscriptions.push_back(pauseSettingsButton->subscribe(UI::EventType::Click, [this] {
        click();
        openSettings();
    }));
    subscriptions.push_back(pauseMainMenuButton->subscribe(UI::EventType::Click, [this] {
        click();
        callbackSet.toMainMenu();
    }));
}

void Menu::buildResultScreen()
{
    std::shared_ptr<UI::Container> frame;
    resultScreen = makeScreen(frames, frame);
    resultPanel = makePanel(frame, NE::Size2{540, 404}, NE::Vector2{370, 158}, 28, 12);

    resultTitle = resultPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{480, 50}));
    resultSubtitle = resultPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{480, 24}));
    resultStats = resultPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{480, 96}));
    resultPrimary = resultPanel->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 300, false)));
    resultSecondary = resultPanel->addButton(UI::Placement::horizontalCenter(buttonSize(assetStore, 300, false)));

    subscriptions.push_back(resultPrimary->subscribe(UI::EventType::Click, [this] {
        click();
        if (resultMode == ResultMode::Cleared) {
            callbackSet.nextLevel();
        } else if (resultMode == ResultMode::Lost) {
            callbackSet.retryLevel();
        } else {
            callbackSet.toMainMenu();
        }
    }));
    subscriptions.push_back(resultSecondary->subscribe(UI::EventType::Click, [this] {
        click();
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

void Menu::click()
{
    if (callbackSet.uiClick) {
        callbackSet.uiClick();
    }
}
}
