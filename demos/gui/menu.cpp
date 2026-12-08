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
    for (const TextTarget& target : textTargets_) {
        const std::string text = localization_.text(textKey(target.key));
        std::visit([&text](const auto& element) { element->setText(text); }, target.element);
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
    textTargets_.push_back(TextTarget{title, UiText::MenuTitle});

    auto start = mainPanel->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(start);
    elements_.text.push_back(start);
    textTargets_.push_back(TextTarget{start, UiText::MenuStart});
    subscriptions_.push_back(start->subscribe(UI::EventType::Click, [this] {
        callbacks_.startGame();
    }));

    auto settings = mainPanel->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(settings);
    elements_.text.push_back(settings);
    textTargets_.push_back(TextTarget{settings, UiText::MenuSettings});
    subscriptions_.push_back(settings->subscribe(UI::EventType::Click, [this] {
        openSettings();
    }));

    auto exit = mainPanel->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(exit);
    elements_.text.push_back(exit);
    textTargets_.push_back(TextTarget{exit, UiText::MenuExit});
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
    textTargets_.push_back(TextTarget{title, UiText::SettingsTitle});

    auto languageLabel = settingsPanel->addLabel(
        UI::Placement::horizontalCenter(NE::Size2{320, 24}));
    elements_.text.push_back(languageLabel);
    textTargets_.push_back(TextTarget{languageLabel, UiText::SettingsLanguage});

    auto languageRow = settingsPanel->addContainer(
        UI::Placement::horizontalCenter(NE::Size2{320, 41}));
    languageRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    languageRu_ = languageRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 140)));
    elements_.buttons.push_back(languageRu_);
    elements_.text.push_back(languageRu_);
    textTargets_.push_back(TextTarget{languageRu_, UiText::LanguageRu});
    subscriptions_.push_back(languageRu_->subscribe(UI::EventType::Click, [this] {
        changeLanguage("ru");
    }));

    languageEn_ = languageRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 140)));
    elements_.buttons.push_back(languageEn_);
    elements_.text.push_back(languageEn_);
    textTargets_.push_back(TextTarget{languageEn_, UiText::LanguageEn});
    subscriptions_.push_back(languageEn_->subscribe(UI::EventType::Click, [this] {
        changeLanguage("en");
    }));

    auto scaleLabel = settingsPanel->addLabel(
        UI::Placement::horizontalCenter(NE::Size2{320, 24}));
    elements_.text.push_back(scaleLabel);
    textTargets_.push_back(TextTarget{scaleLabel, UiText::SettingsScale});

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
    textTargets_.push_back(TextTarget{spinLabel, UiText::SettingsSpinSpeed});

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
    textTargets_.push_back(TextTarget{controlsLabel, UiText::SettingsControls});

    auto bindingRow = settingsPanel->addContainer(
        UI::Placement::horizontalCenter(NE::Size2{436, 60}));
    bindingRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    resetBindingButton_ = bindingRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 240)));
    elements_.buttons.push_back(resetBindingButton_);
    elements_.text.push_back(resetBindingButton_);
    textTargets_.push_back(TextTarget{resetBindingButton_, UiText::SettingsResetFlight});
    subscriptions_.push_back(resetBindingButton_->subscribe(UI::EventType::Click, [this] {
        beginCapture(CaptureAction::ResetFlight);
    }));

    orbitBindingButton_ = bindingRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 240)));
    elements_.buttons.push_back(orbitBindingButton_);
    elements_.text.push_back(orbitBindingButton_);
    textTargets_.push_back(TextTarget{orbitBindingButton_, UiText::SettingsOrbit});
    subscriptions_.push_back(orbitBindingButton_->subscribe(UI::EventType::Click, [this] {
        beginCapture(CaptureAction::Orbit);
    }));

    vsync_ = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.checkboxes.push_back(vsync_);
    elements_.text.push_back(vsync_);
    textTargets_.push_back(TextTarget{vsync_, UiText::SettingsVSync});
    vsync_->setEnabled(vsyncAvailable_);
    subscriptions_.push_back(vsync_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.vsync = event.checked;
    }));

    images_ = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.checkboxes.push_back(images_);
    elements_.text.push_back(images_);
    textTargets_.push_back(TextTarget{images_, UiText::SettingsImages});
    images_->setEnabled(resources_.skinReady);
    subscriptions_.push_back(images_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.images = event.checked;
        applyStyle();
    }));

    font_ = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.checkboxes.push_back(font_);
    elements_.text.push_back(font_);
    textTargets_.push_back(TextTarget{font_, UiText::SettingsBitmap});
    font_->setEnabled(resources_.font.isValid());
    subscriptions_.push_back(font_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.bitmapText = event.checked;
        applyStyle();
    }));

    textFiltering_ = settingsPanel->addCheckbox(
        UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.checkboxes.push_back(textFiltering_);
    elements_.text.push_back(textFiltering_);
    textTargets_.push_back(TextTarget{textFiltering_, UiText::SettingsFiltering});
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
    textTargets_.push_back(TextTarget{apply, UiText::SettingsApply});
    subscriptions_.push_back(apply->subscribe(UI::EventType::Click, [this] {
        applySettings();
    }));

    auto cancel = actionRow->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 240)));
    elements_.buttons.push_back(cancel);
    elements_.text.push_back(cancel);
    textTargets_.push_back(TextTarget{cancel, UiText::SettingsCancel});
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
    textTargets_.push_back(TextTarget{title, UiText::PauseTitle});

    auto resume = pausePanel->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(resume);
    elements_.text.push_back(resume);
    textTargets_.push_back(TextTarget{resume, UiText::PauseResume});
    subscriptions_.push_back(resume->subscribe(UI::EventType::Click, [this] {
        callbacks_.resumeGame();
    }));

    auto settings = pausePanel->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(settings);
    elements_.text.push_back(settings);
    textTargets_.push_back(TextTarget{settings, UiText::PauseSettings});
    subscriptions_.push_back(settings->subscribe(UI::EventType::Click, [this] {
        openSettings();
    }));

    auto home = pausePanel->addButton(
        UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(home);
    elements_.text.push_back(home);
    textTargets_.push_back(TextTarget{home, UiText::PauseMainMenu});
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
    std::string reset = localization_.text(textKey(UiText::SettingsResetFlight)) + ": "
        + NE::keyName(draftControls_.resetFlight);
    std::string orbit = localization_.text(textKey(UiText::SettingsOrbit)) + ": "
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
    callbacks_.showMessage(localization_.text(textKey(UiText::SettingsCaptureKey)));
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
        callbacks_.showMessage(localization_.text(textKey(UiText::SettingsKeyConflict)));
        return;
    }
    *target = key;
    captureAction_ = CaptureAction::None;
    updateBindingButtons();
    callbacks_.showMessage(localization_.text(textKey(UiText::SettingsKeyAssigned)));
}

void Menu::cancelCapture()
{
    captureAction_ = CaptureAction::None;
    updateBindingButtons();
    callbacks_.showMessage(localization_.text(textKey(UiText::SettingsCaptureCancelled)));
}
}
