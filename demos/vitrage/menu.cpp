#include "menu.h"
#include "field.h"
#include "graphics/font.h"
#include "graphics/renderer.h"
#include "gui/element.h"
#include "hud.h"
#include "level.h"
#include "theme.h"

#include <algorithm>
#include <cassert>
#include <cmath>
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
// Панель меню с собственным оформлением: бумажная карточка с плоской тенью,
// рамкой и угловыми метками.
// Наследует контейнер, поэтому дети раскладываются обычными средствами GUI.
class MenuPanel final : public NeuexpEngine::Gui::Container
{
private:
    bool paint(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::Rect& bounds, float scale,
        NeuexpEngine::Gui::State state, NeuexpEngine::ResourceError& error) const override;
};

bool MenuPanel::paint(NeuexpEngine::Renderer2D& renderer, const NeuexpEngine::Rect& bounds, float,
    UI::State, NeuexpEngine::ResourceError&) const
{
    if (bounds.size.width <= 0 || bounds.size.height <= 0) {
        return true;
    }
    const UI::Style& look = style();
    const float left = bounds.position.x;
    const float top = bounds.position.y;
    const float width = bounds.size.width;
    const float height = bounds.size.height;
    const float right = left + bounds.size.width;
    const float bottom = top + bounds.size.height;
    const NeuexpEngine::Color border = look.border;
    const NeuexpEngine::Color accent = look.accent;

    // Плоская смещённая тень и бумажная карточка в духе ретро-печати.
    NeuexpEngine::Color shadow = border;
    shadow.alpha *= 0.30F;
    renderer.drawRectangle(NeuexpEngine::Rect{left + 6, top + 6, width, height}, shadow);
    renderer.drawRectangle(NeuexpEngine::Rect{left, top, width, height}, look.background);
    renderer.drawRectangle(NeuexpEngine::Rect{left + 2, top + 2, width - 4, 8}, look.pressed);

    // Толстая тёмная рамка.
    renderer.drawRectangle(NeuexpEngine::Rect{left, top, width, 2}, border);
    renderer.drawRectangle(NeuexpEngine::Rect{left, bottom - 2, width, 2}, border);
    renderer.drawRectangle(NeuexpEngine::Rect{left, top + 2, 2, height - 4}, border);
    renderer.drawRectangle(NeuexpEngine::Rect{right - 2, top + 2, 2, height - 4}, border);

    // Вторая тонкая рамка и цветные угловые метки.
    NeuexpEngine::Color inner = border;
    inner.alpha *= 0.30F;
    renderer.drawRectangle(NeuexpEngine::Rect{left + 7, top + 7, width - 14, 1}, inner);
    renderer.drawRectangle(NeuexpEngine::Rect{left + 7, bottom - 8, width - 14, 1}, inner);
    renderer.drawRectangle(NeuexpEngine::Rect{left + 7, top + 8, 1, height - 16}, inner);
    renderer.drawRectangle(NeuexpEngine::Rect{right - 8, top + 8, 1, height - 16}, inner);
    constexpr float Marker = 10;
    renderer.drawRectangle(NeuexpEngine::Rect{left + 7, top + 7, Marker, Marker}, accent);
    renderer.drawRectangle(NeuexpEngine::Rect{left + 7, bottom - 7 - Marker, Marker, Marker}, accent);
    renderer.drawRectangle(NeuexpEngine::Rect{right - 7 - Marker, top + 7, Marker, Marker}, accent);
    renderer.drawRectangle(NeuexpEngine::Rect{right - 7 - Marker, bottom - 7 - Marker, Marker, Marker}, accent);
    return true;
}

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

Menu::Menu(const Assets& assets, const NE::Localization& localization, const Profile& gameProfile,
    bool vsyncAvailable, bool profileWritable, MenuCallbacks callbacks)
    : assetStore(assets)
    , localizationRef(localization)
    , profile(gameProfile)
    , callbackSet(std::move(callbacks))
    , vsyncSupported(vsyncAvailable)
    , canSaveProfile(profileWritable)
    , draft(profile.settings)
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
    textFilter = enabled ? NE::TextureFilter::Linear : NE::TextureFilter::Nearest;
    for (const std::shared_ptr<UI::Element>& element : textElements) {
        element->style().textFilter = textFilter;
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
    applyTextFilter(profile.settings.textureFiltering);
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

    subs.push_back(playButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        callbackSet.startCampaign();
    }));
    subs.push_back(levelsButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        showLevelSelect();
    }));
    subs.push_back(mainSettingsButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        openSettings();
    }));
    subs.push_back(exitButton->subscribe(UI::EventType::Click, [this] {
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
        std::shared_ptr<UI::Button>& levelButton = levelButtons[static_cast<std::size_t>(index)];
        levelButton = grid->addButton(
            UI::Placement::sized(NE::Size2{360, 70}, NE::Vector2{static_cast<float>(column) * 390.0F,
                static_cast<float>(row) * 82.0F}));
        textElements.push_back(levelButton);
        subs.push_back(levelButton->subscribe(
            UI::EventType::Click, [this, index] {
            callbackSet.uiClick();
            callbackSet.startLevel(index + 1);
        }));
    }
    levelsBackButton = levelPanel->addButton(UI::Placement::horizontalCenter(buttonSize));
    textElements.push_back(levelsBackButton);
    subs.push_back(levelsBackButton->subscribe(UI::EventType::Click, [this] {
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
    languageRu = languageRow->addButton(UI::Placement::horizontalCenter(languageButtonSize), "РУССКИЙ");
    textElements.push_back(languageRu);
    languageEn = languageRow->addButton(UI::Placement::horizontalCenter(languageButtonSize), "ENGLISH");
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

    subs.push_back(languageRu->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        changeLanguage("ru");
    }));
    subs.push_back(languageEn->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        changeLanguage("en");
    }));
    subs.push_back(volumeMinus->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        changeVolume(-VolumeStep);
    }));
    subs.push_back(volumePlus->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        changeVolume(VolumeStep);
    }));
    subs.push_back(vsyncCheck->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft.vsync = event.checked;
    }));
    subs.push_back(shakeCheck->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft.screenShake = event.checked;
    }));
    subs.push_back(textureCheck->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft.textureFiltering = event.checked;
        callbackSet.previewTextureFiltering(event.checked);
        applyTextFilter(event.checked);
    }));
    subs.push_back(saveSettingsButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        applySettings();
    }));
    subs.push_back(settingsBackButton->subscribe(UI::EventType::Click, [this] {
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

    subs.push_back(resumeButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        callbackSet.resumeGame();
    }));
    subs.push_back(restartButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        callbackSet.restartLevel();
    }));
    subs.push_back(pauseSettingsButton->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        openSettings();
    }));
    subs.push_back(pauseMainMenuButton->subscribe(UI::EventType::Click, [this] {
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

    subs.push_back(resultPrimary->subscribe(UI::EventType::Click, [this] {
        callbackSet.uiClick();
        if (resultMode == ResultMode::Cleared) {
            callbackSet.nextLevel();
        } else if (resultMode == ResultMode::Lost) {
            callbackSet.retryLevel();
        } else {
            callbackSet.toMainMenu();
        }
    }));
    subs.push_back(resultSecondary->subscribe(UI::EventType::Click, [this] {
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
            + std::to_string(profile.progress.unlockedLevel) + " / " + std::to_string(LevelCount));
    } else {
        progressLabel->setText(localizationRef.text("menu.saveUnavailable"));
    }
}

void Menu::refreshLevelButtons()
{
    const std::string dash = "—";
    for (int index = 0; index < LevelCount; ++index) {
        const int level = index + 1;
        const bool unlocked = level <= profile.progress.unlockedLevel;
        const std::string number = twoDigits(level);
        std::string caption;
        if (unlocked) {
            const std::string name = localizationRef.text(levelNameKey(level));
            const int best = profile.progress.bestScores[static_cast<std::size_t>(index)];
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

    resultSubtitle->setText(subtitle);
    resultSecondary->setText(localizationRef.text("result.toMain"));

    std::string stats = levelLine + "\n";
    if (resultMode == ResultMode::Lost) {
        stats += bestLine;
    } else {
        stats += bonusLine + "\n";
        if (lastResult.newRecord) {
            stats += recordLine;
        } else {
            stats += bestLine;
        }
    }
    if (lastResult.saveFailed) {
        stats += "\n" + localizationRef.text("menu.saveUnavailable");
    }
    resultStats->setText(std::move(stats));

    if (resultMode == ResultMode::Lost) {
        resultTitle->setText(localizationRef.text("result.lost"));
        resultPrimary->setText(localizationRef.text("result.retry"));
        resultSecondary->setVisible(true);
    } else {
        resultTitle->setText(localizationRef.text(resultMode == ResultMode::FinalVictory
            ? "result.victory" : "result.cleared"));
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

void Menu::resetSettingsDraft()
{
    draft = profile.settings;
    if (!vsyncSupported) {
        draft.vsync = false;
    }
    vsyncCheck->setChecked(draft.vsync);
    shakeCheck->setChecked(draft.screenShake);
    textureCheck->setChecked(draft.textureFiltering);
}

void Menu::openSettings()
{
    settingsFromPause = gui.screen() == pauseScreen;
    settingsNotice.clear();
    resetSettingsDraft();
    vsyncCheck->setEnabled(vsyncSupported);
    updateVolumeLabel();
    updateLanguageButtons();
    refreshSettingsInfo();
    gui.setScreen(settingsScreen);
}

void Menu::cancelSettings()
{
    resetSettingsDraft();
    std::string error;
    if (!callbackSet.previewLanguage(draft.language, error)) {
        callbackSet.showMessage(error);
    }
    callbackSet.previewVolume(draft.soundVolume);
    callbackSet.previewTextureFiltering(draft.textureFiltering);
    applyTextFilter(draft.textureFiltering);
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
        resetSettingsDraft();
        applyTextFilter(draft.textureFiltering);
        retranslate();
        callbackSet.showMessage(error);
        return;
    }
    settingsNotice.clear();
    applyTextFilter(profile.settings.textureFiltering);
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

bool Menu::drawBackground(NE::Renderer2D& renderer, const NE::UiView& hudView, float realTime, NE::ResourceError& error)
{
    NE::DrawOptions background;
    background.layer = -20;
    renderer.drawTexture(assetStore.backdrop, NE::Rect{0, 0, ReferenceWidth, ReferenceHeight}, background);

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
        const BlockVisual& art = assetStore.blocks[blockVisualIndex(item.kind)];
        NE::Sprite sprite = art.frames[0];
        sprite.size = NE::Size2{BlockWidth * item.scale, BlockHeight * item.scale};
        sprite.transform.origin = NE::Vector2{sprite.size.width * 0.5F, sprite.size.height * 0.5F};
        sprite.transform.position = item.position + NE::Vector2{0,
            std::sin(realTime * 0.55F + static_cast<float>(index) * 1.7F) * 5.0F};
        sprite.transform.rotation = item.rotation
            + std::sin(realTime * 0.30F + static_cast<float>(index)) * 0.045F;
        sprite.color = NE::Color{1, 1, 1, item.alpha};
        NE::DrawOptions spriteOptions;
        spriteOptions.layer = -12;
        renderer.drawSprite(sprite, spriteOptions);
    }

    // Глифы заголовка масштабируются плавно вместе с окном, но не мельче
    // исходных размеров, поэтому блок собирается по фактическим высотам строк.
    const float viewScale = hudView.uiToScreenTransform.m00;
    auto scaledFont = [viewScale](float desired, int minimum) {
        return std::max(desired * viewScale, static_cast<float>(minimum)) / viewScale;
    };
    const float titleScale = scaledFont(1.95F, 2);
    const float taglineScale = scaledFont(0.92F, 1);
    const float descriptionScale = scaledFont(0.92F, 1);
    float cursorY = 176.0F;

    {
        NE::TextLayoutOptions options;
        options.scale = taglineScale;
        NE::TextLayout layout;
        if (!layout.build(assetStore.titleFont, localizationRef.text("menu.kicker"), error, options)) {
            return false;
        }
        NE::DrawOptions draw;
        draw.color = NE::Color{Theme::Teal.red, Theme::Teal.green, Theme::Teal.blue, 0.95F};
        draw.layer = -4;
        renderer.drawText(layout, NE::Vector2{116, cursorY}, draw, textFilter);
    }
    cursorY += assetStore.titleFont.lineHeight() * taglineScale + 8.0F;

    {
        NE::TextLayoutOptions options;
        options.scale = titleScale;
        NE::TextLayout layout;
        if (!layout.build(assetStore.titleFont, "VITRAGE", error, options)) {
            return false;
        }
        NE::DrawOptions draw;
        draw.color = Theme::Vermilion;
        draw.layer = -4;
        renderer.drawText(layout, NE::Vector2{112, cursorY}, draw, textFilter);
    }
    cursorY += assetStore.titleFont.lineHeight() * titleScale + 6.0F;

    {
        NE::TextLayoutOptions options;
        options.scale = taglineScale;
        NE::TextLayout layout;
        if (!layout.build(assetStore.titleFont, localizationRef.text("menu.tagline"), error, options)) {
            return false;
        }
        NE::DrawOptions draw;
        draw.color = NE::Color{Theme::Teal.red, Theme::Teal.green, Theme::Teal.blue, 0.95F};
        draw.layer = -4;
        renderer.drawText(layout, NE::Vector2{116, cursorY}, draw, textFilter);
    }
    cursorY += assetStore.titleFont.lineHeight() * taglineScale + 8.0F;

    // Акцентная линия под заголовком.
    NE::DrawOptions line;
    line.color = Theme::Vermilion;
    line.layer = -3;
    renderer.drawRectangle(NE::Rect{116, cursorY, 124, 3}, line);
    line.color = NE::Color{Theme::Ink.red, Theme::Ink.green, Theme::Ink.blue, 0.35F};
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

    {
        NE::TextLayoutOptions options;
        options.scale = descriptionScale;
        options.width = 430;
        NE::TextLayout layout;
        if (!layout.build(assetStore.bodyFont, localizationRef.text("menu.description"), error, options)) {
            return false;
        }
        NE::DrawOptions draw;
        draw.color = NE::Color{Theme::InkSoft.red, Theme::InkSoft.green, Theme::InkSoft.blue, 0.95F};
        draw.layer = -4;
        renderer.drawText(layout, NE::Vector2{116, cursorY}, draw, textFilter);
    }
    return true;
}

void Menu::drawShade(NE::Renderer2D& renderer, const NE::UiView& hudView, float alpha) const
{
    renderer.setUiView(hudView);
    NE::DrawOptions options;
    options.color = NE::Color{0.100F, 0.080F, 0.120F, alpha};
    options.layer = 0;
    renderer.drawRectangle(NE::Rect{0, 0, hudView.size.width, hudView.size.height}, options);
}
}
