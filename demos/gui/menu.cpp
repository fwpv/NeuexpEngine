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

Menu::Menu(Settings& settings, Controls& controls, const UiResources& resources,
    const NE::Localization& localization, bool vsyncAvailable, MenuCallbacks callbacks)
    : settings_(settings)
    , controls_(controls)
    , resources_(resources)
    , localization_(localization)
    , callbacks_(std::move(callbacks))
    , vsyncAvailable_(vsyncAvailable)
    , draft_(settings)
    , draftControls_(controls)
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
    if (captureAction_ != CaptureAction::None) {
        if (event.type == NE::EventType::KeyPressed) {
            if (event.key == NE::Key::Escape) {
                if (!event.repeat) {
                    cancelCapture();
                }
            } else if (!event.repeat) {
                assignKey(event.key);
            }
        }
        return true;
    }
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
    updateBindingButtons();
}

void Menu::buildMainMenu()
{
    mainScreen_ = std::make_shared<UI::Screen>();

    const NE::Size2 panelSize{340, 340};
    auto mainPanel = mainScreen_->addContainer(UI::Placement::horizontalCenter(panelSize));
    UI::Placement mainPlacement = mainPanel->placement();
    mainPlacement.vertical = UI::Align::Center;
    mainPanel->setPlacement(mainPlacement);
    mainPanel->layout() =
        UI::Layout{UI::Flow::Column, PanelPadding, PanelSpacing, UI::Align::Center};
    mainPanel->setBackgroundVisible(true);
    mainPanel->setScrollable(true);
    mainPanel->setPointerPolicy(UI::PointerPolicy::Block);
    panels_.push_back(Panel{mainPanel, panelSize});

    auto title = mainPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{310, 34}));
    elements_.text.push_back(title);
    labelTargets_.push_back(LabelTarget{title, "menu.title"});

    auto start = mainPanel->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(start);
    elements_.text.push_back(start);
    buttonTargets_.push_back(ButtonTarget{start, "menu.start"});
    subscriptions_.push_back(start->subscribe(UI::EventType::Click, [this] {
        callbacks_.startGame();
    }));

    auto settings = mainPanel->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(settings);
    elements_.text.push_back(settings);
    buttonTargets_.push_back(ButtonTarget{settings, "menu.settings"});
    subscriptions_.push_back(settings->subscribe(UI::EventType::Click, [this] {
        openSettings();
    }));

    auto exit = mainPanel->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(exit);
    elements_.text.push_back(exit);
    buttonTargets_.push_back(ButtonTarget{exit, "menu.exit"});
    subscriptions_.push_back(exit->subscribe(UI::EventType::Click, [this] {
        callbacks_.exitApplication();
    }));
}

void Menu::buildSettingsPage()
{
    settingsScreen_ = std::make_shared<UI::Screen>();

    const NE::Size2 panelSize{480, 680};
    auto settingsPanel = settingsScreen_->addContainer(
        UI::Placement::horizontalCenter(panelSize));
    UI::Placement settingsPlacement = settingsPanel->placement();
    settingsPlacement.vertical = UI::Align::Center;
    settingsPanel->setPlacement(settingsPlacement);
    settingsPanel->layout() =
        UI::Layout{UI::Flow::Column, PanelPadding, PanelSpacing, UI::Align::Center};
    settingsPanel->setBackgroundVisible(true);
    settingsPanel->setScrollable(true);
    settingsPanel->setPointerPolicy(UI::PointerPolicy::Block);
    panels_.push_back(Panel{settingsPanel, panelSize});

    auto title = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{320, 32}));
    elements_.text.push_back(title);
    labelTargets_.push_back(LabelTarget{title, "settings.title"});

    auto languageLabel = settingsPanel->addLabel(
        UI::Placement::horizontalCenter(NE::Size2{320, 24}));
    elements_.text.push_back(languageLabel);
    labelTargets_.push_back(LabelTarget{languageLabel, "settings.language"});

    auto languageRow = settingsPanel->addContainer(
        UI::Placement::horizontalCenter(NE::Size2{320, 41}));
    languageRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    languageRu_ = languageRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 140)));
    elements_.buttons.push_back(languageRu_);
    elements_.text.push_back(languageRu_);
    buttonTargets_.push_back(ButtonTarget{languageRu_, "language.ru"});
    subscriptions_.push_back(languageRu_->subscribe(UI::EventType::Click, [this] {
        changeLanguage("ru");
    }));

    languageEn_ = languageRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 140)));
    elements_.buttons.push_back(languageEn_);
    elements_.text.push_back(languageEn_);
    buttonTargets_.push_back(ButtonTarget{languageEn_, "language.en"});
    subscriptions_.push_back(languageEn_->subscribe(UI::EventType::Click, [this] {
        changeLanguage("en");
    }));

    auto scaleLabel = settingsPanel->addLabel(
        UI::Placement::horizontalCenter(NE::Size2{320, 24}));
    elements_.text.push_back(scaleLabel);
    labelTargets_.push_back(LabelTarget{scaleLabel, "settings.scale"});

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

    auto spinLabel = settingsPanel->addLabel(
        UI::Placement::horizontalCenter(NE::Size2{320, 24}));
    elements_.text.push_back(spinLabel);
    labelTargets_.push_back(LabelTarget{spinLabel, "settings.spinSpeed"});

    auto spinRow = settingsPanel->addContainer(
        UI::Placement::horizontalCenter(NE::Size2{320, 41}));
    spinRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    auto slower = spinRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 96)), "-");
    elements_.buttons.push_back(slower);
    elements_.text.push_back(slower);
    subscriptions_.push_back(slower->subscribe(UI::EventType::Click, [this] {
        changeSpinSpeed(-0.25F);
    }));

    spinSpeedValue_ = spinRow->addNumericIndicator(
        UI::Placement::horizontalCenter(NE::Size2{96, 41}));
    elements_.text.push_back(spinSpeedValue_);

    auto faster = spinRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 96)), "+");
    elements_.buttons.push_back(faster);
    elements_.text.push_back(faster);
    subscriptions_.push_back(faster->subscribe(UI::EventType::Click, [this] {
        changeSpinSpeed(0.25F);
    }));

    auto controlsLabel = settingsPanel->addLabel(
        UI::Placement::horizontalCenter(NE::Size2{320, 24}));
    elements_.text.push_back(controlsLabel);
    labelTargets_.push_back(LabelTarget{controlsLabel, "settings.controls"});

    auto bindingRow = settingsPanel->addContainer(
        UI::Placement::horizontalCenter(NE::Size2{436, 60}));
    bindingRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    resetBindingButton_ = bindingRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 240)));
    elements_.buttons.push_back(resetBindingButton_);
    elements_.text.push_back(resetBindingButton_);
    buttonTargets_.push_back(ButtonTarget{resetBindingButton_, "settings.resetFlight"});
    subscriptions_.push_back(resetBindingButton_->subscribe(UI::EventType::Click, [this] {
        beginCapture(CaptureAction::ResetFlight);
    }));

    orbitBindingButton_ = bindingRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 240)));
    elements_.buttons.push_back(orbitBindingButton_);
    elements_.text.push_back(orbitBindingButton_);
    buttonTargets_.push_back(ButtonTarget{orbitBindingButton_, "settings.orbit"});
    subscriptions_.push_back(orbitBindingButton_->subscribe(UI::EventType::Click, [this] {
        beginCapture(CaptureAction::Orbit);
    }));

    vsync_ = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.checkboxes.push_back(vsync_);
    elements_.text.push_back(vsync_);
    checkboxTargets_.push_back(CheckboxTarget{vsync_, "settings.vsync"});
    vsync_->setEnabled(vsyncAvailable_);
    subscriptions_.push_back(vsync_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.vsync = event.checked;
    }));

    images_ = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.checkboxes.push_back(images_);
    elements_.text.push_back(images_);
    checkboxTargets_.push_back(CheckboxTarget{images_, "settings.images"});
    images_->setEnabled(resources_.skinReady);
    subscriptions_.push_back(images_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.images = event.checked;
        applyStyle();
    }));

    font_ = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.checkboxes.push_back(font_);
    elements_.text.push_back(font_);
    checkboxTargets_.push_back(CheckboxTarget{font_, "settings.bitmap"});
    font_->setEnabled(resources_.font.isValid());
    subscriptions_.push_back(font_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.bitmapText = event.checked;
        applyStyle();
    }));

    textFiltering_ = settingsPanel->addCheckbox(
        UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.checkboxes.push_back(textFiltering_);
    elements_.text.push_back(textFiltering_);
    checkboxTargets_.push_back(CheckboxTarget{textFiltering_, "settings.filtering"});
    subscriptions_.push_back(textFiltering_->subscribe(UI::EventType::Change,
        [this](const UI::Event& event) {
            draft_.textFiltering = event.checked;
            applyStyle();
        }));

    auto actionRow = settingsPanel->addContainer(
        UI::Placement::horizontalCenter(NE::Size2{436, 60}));
    actionRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    auto apply = actionRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 240)));
    elements_.buttons.push_back(apply);
    elements_.text.push_back(apply);
    buttonTargets_.push_back(ButtonTarget{apply, "settings.apply"});
    subscriptions_.push_back(apply->subscribe(UI::EventType::Click, [this] {
        applySettings();
    }));

    auto cancel = actionRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 240)));
    elements_.buttons.push_back(cancel);
    elements_.text.push_back(cancel);
    buttonTargets_.push_back(ButtonTarget{cancel, "settings.cancel"});
    subscriptions_.push_back(cancel->subscribe(UI::EventType::Click, [this] {
        closeSettings();
    }));
}

void Menu::buildPausePage()
{
    pauseScreen_ = std::make_shared<UI::Screen>();

    const NE::Size2 panelSize{340, 320};
    auto pausePanel = pauseScreen_->addContainer(UI::Placement::horizontalCenter(panelSize));
    UI::Placement pausePlacement = pausePanel->placement();
    pausePlacement.vertical = UI::Align::Center;
    pausePanel->setPlacement(pausePlacement);
    pausePanel->layout() =
        UI::Layout{UI::Flow::Column, PanelPadding, PanelSpacing, UI::Align::Center};
    pausePanel->setBackgroundVisible(true);
    pausePanel->setScrollable(true);
    pausePanel->setPointerPolicy(UI::PointerPolicy::Block);
    panels_.push_back(Panel{pausePanel, panelSize});

    auto title = pausePanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.text.push_back(title);
    labelTargets_.push_back(LabelTarget{title, "pause.title"});

    auto resume = pausePanel->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(resume);
    elements_.text.push_back(resume);
    buttonTargets_.push_back(ButtonTarget{resume, "pause.resume"});
    subscriptions_.push_back(resume->subscribe(UI::EventType::Click, [this] {
        callbacks_.resumeGame();
    }));

    auto settings = pausePanel->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(settings);
    elements_.text.push_back(settings);
    buttonTargets_.push_back(ButtonTarget{settings, "pause.settings"});
    subscriptions_.push_back(settings->subscribe(UI::EventType::Click, [this] {
        openSettings();
    }));

    auto home = pausePanel->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(home);
    elements_.text.push_back(home);
    buttonTargets_.push_back(ButtonTarget{home, "pause.mainMenu"});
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
    draftControls_ = controls_;
    captureAction_ = CaptureAction::None;
    vsync_->setChecked(draft_.vsync);
    images_->setChecked(draft_.images);
    font_->setChecked(draft_.bitmapText);
    textFiltering_->setChecked(draft_.textFiltering);
    scaleValue_->setValue(draft_.scale, 2);
    spinSpeedValue_->setValue(draft_.spinSpeed, 2);
    updateLanguageButtons();
    updateBindingButtons();
    applyStyle();
    settingsFromPause_ = paused_;
    gui_.setScreen(settingsScreen_);
}

void Menu::closeSettings()
{
    draft_ = settings_;
    draftControls_ = controls_;
    captureAction_ = CaptureAction::None;
    updateBindingButtons();
    applyStyle();
    gui_.setScreen(settingsFromPause_ ? pauseScreen_ : mainScreen_);
}

void Menu::applySettings()
{
    std::string error;
    if (!callbacks_.applyProfile(draft_, draftControls_, error)) {
        callbacks_.showMessage(error);
        return;
    }
    closeSettings();
}

void Menu::changeScale(float delta)
{
    draft_.scale = std::clamp(draft_.scale + delta, MinScale, MaxScale);
    scaleValue_->setValue(draft_.scale, 2);
}

void Menu::changeSpinSpeed(float delta)
{
    draft_.spinSpeed = std::clamp(draft_.spinSpeed + delta, MinSpinSpeed, MaxSpinSpeed);
    spinSpeedValue_->setValue(draft_.spinSpeed, 2);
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
}

void Menu::updateLanguageButtons()
{
    languageRu_->setEnabled(settings_.language != "ru");
    languageEn_->setEnabled(settings_.language != "en");
}

void Menu::updateBindingButtons()
{
    std::string reset = localization_.text("settings.resetFlight") + ": "
        + NE::keyName(draftControls_.resetFlight);
    std::string orbit = localization_.text("settings.orbit") + ": "
        + NE::keyName(draftControls_.orbit);
    if (captureAction_ == CaptureAction::ResetFlight) {
        reset += " ...";
    } else if (captureAction_ == CaptureAction::Orbit) {
        orbit += " ...";
    }
    resetBindingButton_->setText(std::move(reset));
    orbitBindingButton_->setText(std::move(orbit));
}

void Menu::beginCapture(CaptureAction action)
{
    captureAction_ = action;
    updateBindingButtons();
    callbacks_.showMessage(localization_.text("settings.captureKey"));
}

void Menu::assignKey(NE::Key key)
{
    if (key == NE::Key::Unknown) {
        return;
    }
    NE::Key* target = captureAction_ == CaptureAction::ResetFlight
        ? &draftControls_.resetFlight : &draftControls_.orbit;
    const NE::Key other = captureAction_ == CaptureAction::ResetFlight
        ? draftControls_.orbit : draftControls_.resetFlight;
    if (key == other) {
        callbacks_.showMessage(localization_.text("settings.keyConflict"));
        return;
    }
    *target = key;
    captureAction_ = CaptureAction::None;
    updateBindingButtons();
    callbacks_.showMessage(localization_.text("settings.keyAssigned"));
}

void Menu::cancelCapture()
{
    captureAction_ = CaptureAction::None;
    updateBindingButtons();
    callbacks_.showMessage(localization_.text("settings.captureCancelled"));
}
}
