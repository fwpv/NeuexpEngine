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

Menu::Menu(const Settings& settings, const Controls& controls, const UiResources& resources,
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
            cancelSettings();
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
    const float availableWidth = std::max(0.0F, (static_cast<float>(viewport.width) - PanelHorizontalMargin) / scale);
    const float availableHeight = std::max(0.0F, (static_cast<float>(viewport.height) - PanelVerticalMargin) / scale);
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
    mainTitle_->setText(localization_.text("menu.title"));
    mainStartButton_->setText(localization_.text("menu.start"));
    mainSettingsButton_->setText(localization_.text("menu.settings"));
    mainExitButton_->setText(localization_.text("menu.exit"));

    pauseTitle_->setText(localization_.text("pause.title"));
    pauseResumeButton_->setText(localization_.text("pause.resume"));
    pauseSettingsButton_->setText(localization_.text("pause.settings"));
    pauseMainMenuButton_->setText(localization_.text("pause.mainMenu"));

    settingsTitle_->setText(localization_.text("settings.title"));
    settingsLanguageLabel_->setText(localization_.text("settings.language"));
    languageRu_->setText(localization_.text("language.ru"));
    languageEn_->setText(localization_.text("language.en"));
    settingsScaleLabel_->setText(localization_.text("settings.scale"));
    settingsSpinSpeedLabel_->setText(localization_.text("settings.spinSpeed"));
    settingsControlsLabel_->setText(localization_.text("settings.controls"));
    resetBindingButton_->setText(localization_.text("settings.resetFlight"));
    orbitBindingButton_->setText(localization_.text("settings.orbit"));
    vsync_->setText(localization_.text("settings.vsync"));
    images_->setText(localization_.text("settings.images"));
    font_->setText(localization_.text("settings.bitmap"));
    textFiltering_->setText(localization_.text("settings.filtering"));
    applyButton_->setText(localization_.text("settings.apply"));
    cancelButton_->setText(localization_.text("settings.cancel"));

    updateLanguageButtons();
    updateBindingButtons();
}

void Menu::buildMainMenu()
{
    mainScreen_ = std::make_shared<UI::Screen>();

    const NE::Size2 panelSize{340, 340};
    const auto mainPanel = mainScreen_->addContainer(UI::Placement::horizontalCenter(panelSize));
    UI::Placement mainPlacement = mainPanel->placement();
    mainPlacement.vertical = UI::Align::Center;
    mainPanel->setPlacement(mainPlacement);
    mainPanel->layout() = UI::Layout{UI::Flow::Column, PanelPadding, PanelSpacing, UI::Align::Center};
    mainPanel->setBackgroundVisible(true);
    mainPanel->setScrollable(true);
    mainPanel->setPointerPolicy(UI::PointerPolicy::Block);
    panels_.push_back(Panel{mainPanel, panelSize});

    mainTitle_ = mainPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{310, 34}));
    elements_.text.push_back(mainTitle_);

    mainStartButton_ = mainPanel->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(mainStartButton_);
    elements_.text.push_back(mainStartButton_);
    subscriptions_.push_back(mainStartButton_->subscribe(UI::EventType::Click, [this] {
        callbacks_.startGame();
    }));

    mainSettingsButton_ = mainPanel->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(mainSettingsButton_);
    elements_.text.push_back(mainSettingsButton_);
    subscriptions_.push_back(mainSettingsButton_->subscribe(UI::EventType::Click, [this] {
        openSettings();
    }));

    mainExitButton_ = mainPanel->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(mainExitButton_);
    elements_.text.push_back(mainExitButton_);
    subscriptions_.push_back(mainExitButton_->subscribe(UI::EventType::Click, [this] {
        callbacks_.exitApplication();
    }));
}

void Menu::buildSettingsPage()
{
    settingsScreen_ = std::make_shared<UI::Screen>();

    const NE::Size2 panelSize{480, 680};
    const auto settingsPanel = settingsScreen_->addContainer(UI::Placement::horizontalCenter(panelSize));
    UI::Placement settingsPlacement = settingsPanel->placement();
    settingsPlacement.vertical = UI::Align::Center;
    settingsPanel->setPlacement(settingsPlacement);
    settingsPanel->layout() = UI::Layout{UI::Flow::Column, PanelPadding, PanelSpacing, UI::Align::Center};
    settingsPanel->setBackgroundVisible(true);
    settingsPanel->setScrollable(true);
    settingsPanel->setPointerPolicy(UI::PointerPolicy::Block);
    panels_.push_back(Panel{settingsPanel, panelSize});

    settingsTitle_ = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{320, 32}));
    elements_.text.push_back(settingsTitle_);

    settingsLanguageLabel_ = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{320, 24}));
    elements_.text.push_back(settingsLanguageLabel_);

    const auto languageRow = settingsPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{320, 41}));
    languageRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    languageRu_ = languageRow->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 140)));
    elements_.buttons.push_back(languageRu_);
    elements_.text.push_back(languageRu_);
    subscriptions_.push_back(languageRu_->subscribe(UI::EventType::Click, [this] {
        changeLanguage("ru");
    }));

    languageEn_ = languageRow->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 140)));
    elements_.buttons.push_back(languageEn_);
    elements_.text.push_back(languageEn_);
    subscriptions_.push_back(languageEn_->subscribe(UI::EventType::Click, [this] {
        changeLanguage("en");
    }));

    settingsScaleLabel_ = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{320, 24}));
    elements_.text.push_back(settingsScaleLabel_);

    const auto scaleRow = settingsPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{320, 41}));
    scaleRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    const auto less = scaleRow->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 96)), "-");
    elements_.buttons.push_back(less);
    elements_.text.push_back(less);
    subscriptions_.push_back(less->subscribe(UI::EventType::Click, [this] {
        changeScale(-0.25F);
    }));

    scaleValue_ = scaleRow->addNumericIndicator(UI::Placement::horizontalCenter(NE::Size2{96, 41}));
    elements_.text.push_back(scaleValue_);

    const auto more = scaleRow->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 96)), "+");
    elements_.buttons.push_back(more);
    elements_.text.push_back(more);
    subscriptions_.push_back(more->subscribe(UI::EventType::Click, [this] {
        changeScale(0.25F);
    }));

    settingsSpinSpeedLabel_ = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{320, 24}));
    elements_.text.push_back(settingsSpinSpeedLabel_);

    const auto spinRow = settingsPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{320, 41}));
    spinRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    const auto slower = spinRow->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 96)), "-");
    elements_.buttons.push_back(slower);
    elements_.text.push_back(slower);
    subscriptions_.push_back(slower->subscribe(UI::EventType::Click, [this] {
        changeSpinSpeed(-0.25F);
    }));

    spinSpeedValue_ = spinRow->addNumericIndicator(UI::Placement::horizontalCenter(NE::Size2{96, 41}));
    elements_.text.push_back(spinSpeedValue_);

    const auto faster = spinRow->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 96)), "+");
    elements_.buttons.push_back(faster);
    elements_.text.push_back(faster);
    subscriptions_.push_back(faster->subscribe(UI::EventType::Click, [this] {
        changeSpinSpeed(0.25F);
    }));

    settingsControlsLabel_ = settingsPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{320, 24}));
    elements_.text.push_back(settingsControlsLabel_);

    const auto bindingRow = settingsPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{436, 60}));
    bindingRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    resetBindingButton_ = bindingRow->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 240)));
    elements_.buttons.push_back(resetBindingButton_);
    elements_.text.push_back(resetBindingButton_);
    subscriptions_.push_back(resetBindingButton_->subscribe(UI::EventType::Click, [this] {
        beginCapture(CaptureAction::ResetFlight);
    }));

    orbitBindingButton_ = bindingRow->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 240)));
    elements_.buttons.push_back(orbitBindingButton_);
    elements_.text.push_back(orbitBindingButton_);
    subscriptions_.push_back(orbitBindingButton_->subscribe(UI::EventType::Click, [this] {
        beginCapture(CaptureAction::Orbit);
    }));

    vsync_ = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.checkboxes.push_back(vsync_);
    elements_.text.push_back(vsync_);
    vsync_->setEnabled(vsyncAvailable_);
    subscriptions_.push_back(vsync_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.vsync = event.checked;
    }));

    images_ = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.checkboxes.push_back(images_);
    elements_.text.push_back(images_);
    subscriptions_.push_back(images_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.images = event.checked;
        applyStyle();
    }));

    font_ = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.checkboxes.push_back(font_);
    elements_.text.push_back(font_);
    subscriptions_.push_back(font_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.bitmapText = event.checked;
        applyStyle();
    }));

    textFiltering_ = settingsPanel->addCheckbox(UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.checkboxes.push_back(textFiltering_);
    elements_.text.push_back(textFiltering_);
    subscriptions_.push_back(textFiltering_->subscribe(UI::EventType::Change, [this](const UI::Event& event) {
        draft_.textFiltering = event.checked;
        applyStyle();
    }));

    const auto actionRow = settingsPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{436, 60}));
    actionRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    applyButton_ = actionRow->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 240)));
    elements_.buttons.push_back(applyButton_);
    elements_.text.push_back(applyButton_);
    subscriptions_.push_back(applyButton_->subscribe(UI::EventType::Click, [this] {
        applySettings();
    }));

    cancelButton_ = actionRow->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 240)));
    elements_.buttons.push_back(cancelButton_);
    elements_.text.push_back(cancelButton_);
    subscriptions_.push_back(cancelButton_->subscribe(UI::EventType::Click, [this] {
        cancelSettings();
    }));
}

void Menu::buildPausePage()
{
    pauseScreen_ = std::make_shared<UI::Screen>();

    const NE::Size2 panelSize{340, 320};
    const auto pausePanel = pauseScreen_->addContainer(UI::Placement::horizontalCenter(panelSize));
    UI::Placement pausePlacement = pausePanel->placement();
    pausePlacement.vertical = UI::Align::Center;
    pausePanel->setPlacement(pausePlacement);
    pausePanel->layout() = UI::Layout{UI::Flow::Column, PanelPadding, PanelSpacing, UI::Align::Center};
    pausePanel->setBackgroundVisible(true);
    pausePanel->setScrollable(true);
    pausePanel->setPointerPolicy(UI::PointerPolicy::Block);
    panels_.push_back(Panel{pausePanel, panelSize});

    pauseTitle_ = pausePanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{310, 30}));
    elements_.text.push_back(pauseTitle_);

    pauseResumeButton_ = pausePanel->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(pauseResumeButton_);
    elements_.text.push_back(pauseResumeButton_);
    subscriptions_.push_back(pauseResumeButton_->subscribe(UI::EventType::Click, [this] {
        callbacks_.resumeGame();
    }));

    pauseSettingsButton_ = pausePanel->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(pauseSettingsButton_);
    elements_.text.push_back(pauseSettingsButton_);
    subscriptions_.push_back(pauseSettingsButton_->subscribe(UI::EventType::Click, [this] {
        openSettings();
    }));

    pauseMainMenuButton_ = pausePanel->addButton(UI::Placement::horizontalCenter(buttonSize(resources_, 230)));
    elements_.buttons.push_back(pauseMainMenuButton_);
    elements_.text.push_back(pauseMainMenuButton_);
    subscriptions_.push_back(pauseMainMenuButton_->subscribe(UI::EventType::Click, [this] {
        callbacks_.goToMainMenu();
    }));
}

void Menu::applyStyle()
{
    textFiltering_->setEnabled(GuiDemo::textFilteringAvailable(draft_));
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

void Menu::cancelSettings()
{
    draft_ = settings_;
    draftControls_ = controls_;
    captureAction_ = CaptureAction::None;
    updateBindingButtons();
    applyStyle();
    restoreLanguagePreview();
    retranslate();
    gui_.setScreen(settingsFromPause_ ? pauseScreen_ : mainScreen_);
}

void Menu::applySettings()
{
    std::string error;
    if (!callbacks_.applyProfile(draft_, draftControls_, error)) {
        callbacks_.showMessage(error);
        return;
    }
    gui_.setScreen(settingsFromPause_ ? pauseScreen_ : mainScreen_);
}

void Menu::changeScale(float delta)
{
    draft_.scale = std::clamp(draft_.scale + delta, MinScale, MaxScale);
    scaleValue_->setValue(draft_.scale, 2);
    // Доступность сглаживания зависит от масштаба: на 1:1 настройка ничего не меняет.
    applyStyle();
}

void Menu::changeSpinSpeed(float delta)
{
    draft_.spinSpeed = std::clamp(draft_.spinSpeed + delta, MinSpinSpeed, MaxSpinSpeed);
    spinSpeedValue_->setValue(draft_.spinSpeed, 2);
}

void Menu::changeLanguage(const std::string& code)
{
    if (draft_.language == code) {
        return;
    }
    std::string error;
    if (!callbacks_.selectLanguage(code, error)) {
        callbacks_.showMessage(error);
        return;
    }
    draft_.language = code;
    retranslate();
}

// Отмена возвращает язык, сохранённый в профиле.
void Menu::restoreLanguagePreview()
{
    std::string error;
    if (!callbacks_.selectLanguage(settings_.language, error)) {
        callbacks_.showMessage(error);
    }
}

void Menu::updateLanguageButtons()
{
    languageRu_->setEnabled(draft_.language != "ru");
    languageEn_->setEnabled(draft_.language != "en");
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
    NE::Key* target = &draftControls_.orbit;
    NE::Key other = draftControls_.resetFlight;
    if (captureAction_ == CaptureAction::ResetFlight) {
        target = &draftControls_.resetFlight;
        other = draftControls_.orbit;
    }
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
