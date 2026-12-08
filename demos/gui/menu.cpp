#include "menu.h"

#include <algorithm>
#include <string>
#include <utility>

namespace GuiDemo
{
namespace NE = NeuexpEngine;

constexpr int PanelHorizontalMargin = 16;
constexpr int PanelVerticalMargin = 84;
constexpr float PanelPadding = 14;
constexpr float PanelSpacing = 8;

Menu::Menu(Settings& settings, const UiResources& resources,
    const NE::Localization& localization, bool vsyncAvailable, MenuCallbacks callbacks)
    : settings_(settings)
    , resources_(resources)
    , localization_(localization)
    , callbacks_(std::move(callbacks))
    , vsyncAvailable_(vsyncAvailable)
    , draft_(settings)
{
}

void Menu::build()
{
    buildMainMenu();
    buildSettingsPage();
    buildPausePage();
    applyStyle();
    retranslate();
}

void Menu::showMain()
{
    paused_ = false;
    gui_.setScreen(mainScreen_);
}

void Menu::showPause()
{
    paused_ = true;
    gui_.setScreen(pauseScreen_);
}

bool Menu::handle(const NE::Event& event)
{
    if (gui_.handle(event)) {
        return true;
    }
    if (event.type == NE::EventType::KeyPressed && event.key == NE::Key::Escape && !event.repeat) {
        if (settingsOpen()) {
            closeSettings();
            return true;
        }
        if (paused_) {
            callbacks_.resumeGame();
            return true;
        }
        callbacks_.exitApplication();
        return true;
    }
    return false;
}

bool Menu::draw(NE::Renderer2D& renderer, NE::ResourceError& error)
{
    return gui_.draw(renderer, error);
}

bool Menu::setViewport(const NE::Viewport& viewport, float scale)
{
    const float availableWidth = std::max(0.0F,
        (static_cast<float>(viewport.width) - PanelHorizontalMargin) / scale);
    const float availableHeight = std::max(0.0F,
        (static_cast<float>(viewport.height) - PanelVerticalMargin) / scale);
    for (Panel& panel : panels_) {
        UI::Placement placement = panel.element->placement();
        placement.size.width = std::min(panel.designSize.width, availableWidth);
        placement.size.height = std::min(panel.designSize.height, availableHeight);
        panel.element->setPlacement(placement);
    }
    return gui_.setViewport(viewport, scale);
}

bool Menu::settingsOpen() const
{
    return gui_.screen() == settingsScreen_;
}

float Menu::scale() const
{
    return draft_.scale;
}

void Menu::retranslate()
{
    for (const LabelTarget& target : labelTargets_) {
        target.element->setText(localization_.text(target.key));
    }
    for (const ButtonTarget& target : buttonTargets_) {
        target.element->setText(localization_.text(target.key));
    }
    for (const CheckboxTarget& target : checkboxTargets_) {
        target.element->setText(localization_.text(target.key));
    }
    updateLanguageButtons();
}

void Menu::buildMainMenu()
{
    mainScreen_ = std::make_shared<UI::Screen>();

    auto mainPanel = panel(mainScreen_, NE::Size2{340, 340});

    makeLabel(mainPanel, UI::Placement::horizontalCenter(NE::Size2{310, 34}), "menu.title");

    auto start = makeButton(mainPanel,
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)), "menu.start");
    subscriptions_.push_back(start->subscribe(UI::EventType::Click, [this] {
        callbacks_.startGame();
    }));

    auto options = makeButton(mainPanel,
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)), "menu.settings");
    subscriptions_.push_back(options->subscribe(UI::EventType::Click, [this] {
        openSettings();
    }));

    auto exit = makeButton(mainPanel,
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)), "menu.exit");
    subscriptions_.push_back(exit->subscribe(UI::EventType::Click, [this] {
        callbacks_.exitApplication();
    }));
}

void Menu::buildSettingsPage()
{
    settingsScreen_ = std::make_shared<UI::Screen>();

    auto settingsPanel = panel(settingsScreen_, NE::Size2{360, 580});

    makeLabel(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{320, 32}),
        "settings.title");

    auto scaleRow = settingsPanel->addContainer(
        UI::Placement::horizontalCenter(NE::Size2{320, 41}));
    scaleRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    auto less = scaleRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 96)), "-");
    elements_.buttons.push_back(less);
    elements_.text.push_back(less);
    subscriptions_.push_back(less->subscribe(UI::EventType::Click, [this] {
        changeScale(-0.25F);
    }));

    scaleValue_ = scaleRow->addNumericIndicator(
        UI::Placement::horizontalCenter(NE::Size2{96, 41}));
    elements_.text.push_back(scaleValue_);

    auto more = scaleRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 96)), "+");
    elements_.buttons.push_back(more);
    elements_.text.push_back(more);
    subscriptions_.push_back(more->subscribe(UI::EventType::Click, [this] {
        changeScale(0.25F);
    }));

    makeLabel(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{320, 24}),
        "settings.scale");

    vsync_ = makeCheckbox(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{310, 30}),
        "settings.vsync");
    vsync_->setEnabled(vsyncAvailable_);
    subscriptions_.push_back(vsync_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.vsync = event.checked;
    }));

    images_ = makeCheckbox(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{310, 30}),
        "settings.images");
    images_->setEnabled(resources_.skinReady);
    subscriptions_.push_back(images_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.images = event.checked;
        applyStyle();
    }));

    font_ = makeCheckbox(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{310, 30}),
        "settings.bitmap");
    font_->setEnabled(resources_.font.isValid());
    subscriptions_.push_back(font_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.bitmapText = event.checked;
        applyStyle();
    }));

    textFiltering_ = makeCheckbox(settingsPanel,
        UI::Placement::horizontalCenter(NE::Size2{310, 30}), "settings.filtering");
    subscriptions_.push_back(textFiltering_->subscribe(UI::EventType::Change,
        [this](const UI::Event& event) {
            draft_.textFiltering = event.checked;
            applyStyle();
        }));

    makeLabel(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{320, 24}),
        "settings.language");

    auto languageRow = settingsPanel->addContainer(
        UI::Placement::horizontalCenter(NE::Size2{320, 41}));
    languageRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    languageRu_ = makeButton(languageRow,
        UI::Placement::horizontalCenter(buttonSize(resources_, 140)), "language.ru");
    subscriptions_.push_back(languageRu_->subscribe(UI::EventType::Click, [this] {
        changeLanguage("ru");
    }));

    languageEn_ = makeButton(languageRow,
        UI::Placement::horizontalCenter(buttonSize(resources_, 140)), "language.en");
    subscriptions_.push_back(languageEn_->subscribe(UI::EventType::Click, [this] {
        changeLanguage("en");
    }));

    auto apply = makeButton(settingsPanel,
        UI::Placement::horizontalCenter(buttonSize(resources_, 250)), "settings.apply");
    subscriptions_.push_back(apply->subscribe(UI::EventType::Click, [this] {
        applySettings();
    }));

    auto cancel = makeButton(settingsPanel,
        UI::Placement::horizontalCenter(buttonSize(resources_, 250)), "settings.cancel");
    subscriptions_.push_back(cancel->subscribe(UI::EventType::Click, [this] {
        closeSettings();
    }));

    auto hint = makeLabel(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{320, 68}),
        "settings.hint");
    hint->style().debugPixel = 2;
}

void Menu::buildPausePage()
{
    pauseScreen_ = std::make_shared<UI::Screen>();

    auto pausePanel = panel(pauseScreen_, NE::Size2{340, 320});

    makeLabel(pausePanel, UI::Placement::horizontalCenter(NE::Size2{310, 30}), "pause.title");

    auto resume = makeButton(pausePanel,
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)), "pause.resume");
    subscriptions_.push_back(resume->subscribe(UI::EventType::Click, [this] {
        callbacks_.resumeGame();
    }));

    auto options = makeButton(pausePanel,
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)), "pause.settings");
    subscriptions_.push_back(options->subscribe(UI::EventType::Click, [this] {
        openSettings();
    }));

    auto home = makeButton(pausePanel,
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)), "pause.mainMenu");
    subscriptions_.push_back(home->subscribe(UI::EventType::Click, [this] {
        callbacks_.goToMainMenu();
    }));
}

void Menu::applyStyle()
{
    textFiltering_->setEnabled(draft_.bitmapText && resources_.font.isValid());
    GuiDemo::applyStyle(resources_, draft_, elements_);
}

void Menu::openSettings()
{
    draft_ = settings_;
    vsync_->setChecked(draft_.vsync);
    images_->setChecked(draft_.images);
    font_->setChecked(draft_.bitmapText);
    textFiltering_->setChecked(draft_.textFiltering);
    scaleValue_->setValue(draft_.scale, 2);
    updateLanguageButtons();
    applyStyle();
    settingsFromPause_ = paused_;
    gui_.setScreen(settingsScreen_);
}

void Menu::closeSettings()
{
    draft_ = settings_;
    applyStyle();
    gui_.setScreen(settingsFromPause_ ? pauseScreen_ : mainScreen_);
}

void Menu::applySettings()
{
    if (draft_.vsync != settings_.vsync) {
        std::string error;
        if (!callbacks_.setVSync(draft_.vsync, error)) {
            callbacks_.showMessage(error);
            return;
        }
    }
    std::string error;
    if (!callbacks_.saveProfile(draft_, error)) {
        std::string rollbackError;
        if (!callbacks_.setVSync(settings_.vsync, rollbackError)) {
            error += " / " + rollbackError;
        }
        callbacks_.showMessage(error);
        return;
    }
    settings_ = draft_;
    callbacks_.settingsApplied();
    callbacks_.showMessage(localization_.text("settings.saved") + " / "
        + std::string(ProfileFileName));
    closeSettings();
}

void Menu::changeScale(float delta)
{
    draft_.scale = std::clamp(draft_.scale + delta, MinScale, MaxScale);
    scaleValue_->setValue(draft_.scale, 2);
}

void Menu::changeLanguage(const std::string& code)
{
    if (settings_.language == code) {
        return;
    }
    std::string error;
    if (!callbacks_.setLanguage(code, error)) {
        callbacks_.showMessage(error);
        return;
    }
    draft_.language = settings_.language;
    retranslate();
    callbacks_.showMessage(localization_.text("settings.languageSaved"));
}

void Menu::updateLanguageButtons()
{
    languageRu_->setEnabled(settings_.language != "ru");
    languageEn_->setEnabled(settings_.language != "en");
}

std::shared_ptr<UI::Label> Menu::makeLabel(const std::shared_ptr<UI::Container>& parent,
    const UI::Placement& placement, std::string key)
{
    std::shared_ptr<UI::Label> element = parent->addLabel(placement);
    elements_.text.push_back(element);
    labelTargets_.push_back(LabelTarget{element, std::move(key)});
    return element;
}

std::shared_ptr<UI::Button> Menu::makeButton(const std::shared_ptr<UI::Container>& parent,
    const UI::Placement& placement, std::string key)
{
    std::shared_ptr<UI::Button> element = parent->addButton(placement);
    elements_.buttons.push_back(element);
    elements_.text.push_back(element);
    buttonTargets_.push_back(ButtonTarget{element, std::move(key)});
    return element;
}

std::shared_ptr<UI::Checkbox> Menu::makeCheckbox(const std::shared_ptr<UI::Container>& parent,
    const UI::Placement& placement, std::string key)
{
    std::shared_ptr<UI::Checkbox> element = parent->addCheckbox(placement);
    elements_.checkboxes.push_back(element);
    elements_.text.push_back(element);
    checkboxTargets_.push_back(CheckboxTarget{element, std::move(key)});
    return element;
}

std::shared_ptr<UI::Container> Menu::panel(const std::shared_ptr<UI::Screen>& page,
    NE::Size2 designSize)
{
    auto result = page->addContainer(UI::Placement::horizontalCenter(designSize));
    UI::Placement placement = result->placement();
    placement.vertical = UI::Align::Center;
    result->setPlacement(placement);
    result->layout() = UI::Layout{UI::Flow::Column, PanelPadding, PanelSpacing, UI::Align::Center};
    result->setBackgroundVisible(true);
    result->setScrollable(true);
    result->setPointerPolicy(UI::PointerPolicy::Block);
    panels_.push_back(Panel{result, designSize});
    return result;
}
}
