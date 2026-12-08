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
constexpr float SettingStep = 0.25F;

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

    auto mainPanel = panel(mainScreen_, NE::Size2{340, 340});

    makeLabel(mainPanel, UI::Placement::horizontalCenter(NE::Size2{310, 34}), "menu.title");
    makeButton(mainPanel, UI::Placement::horizontalCenter(buttonSize(resources_, 230)),
        "menu.start", [this] { callbacks_.startGame(); });
    makeButton(mainPanel, UI::Placement::horizontalCenter(buttonSize(resources_, 230)),
        "menu.settings", [this] { openSettings(); });
    makeButton(mainPanel, UI::Placement::horizontalCenter(buttonSize(resources_, 230)),
        "menu.exit", [this] { callbacks_.exitApplication(); });
}

void Menu::buildSettingsPage()
{
    settingsScreen_ = std::make_shared<UI::Screen>();

    auto settingsPanel = panel(settingsScreen_, NE::Size2{480, 680});
    makeLabel(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{320, 32}),
        "settings.title");

    makeLabel(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{320, 24}),
        "settings.language");

    auto languageRow = settingsPanel->addContainer(
        UI::Placement::horizontalCenter(NE::Size2{320, 41}));
    languageRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    languageRu_ = makeButton(languageRow,
        UI::Placement::horizontalCenter(buttonSize(resources_, 140)), "language.ru",
        [this] { changeLanguage("ru"); });
    languageEn_ = makeButton(languageRow,
        UI::Placement::horizontalCenter(buttonSize(resources_, 140)), "language.en",
        [this] { changeLanguage("en"); });

    buildValueRow(settingsPanel, "settings.scale", scaleValue_,
        [this](float delta) { changeScale(delta); });
    buildValueRow(settingsPanel, "settings.spinSpeed", spinSpeedValue_,
        [this](float delta) { changeSpinSpeed(delta); });

    makeLabel(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{320, 24}),
        "settings.controls");

    auto bindingRow = settingsPanel->addContainer(
        UI::Placement::horizontalCenter(NE::Size2{436, 60}));
    bindingRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    resetBindingButton_ = makeButton(bindingRow,
        UI::Placement::horizontalCenter(buttonSize(resources_, 240)), "settings.resetFlight",
        [this] { beginCapture(CaptureAction::ResetFlight); });
    orbitBindingButton_ = makeButton(bindingRow,
        UI::Placement::horizontalCenter(buttonSize(resources_, 240)), "settings.orbit",
        [this] { beginCapture(CaptureAction::Orbit); });

    vsync_ = makeCheckbox(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{310, 30}),
        "settings.vsync", [this](bool checked) { draft_.vsync = checked; });
    vsync_->setEnabled(vsyncAvailable_);

    images_ = makeCheckbox(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{310, 30}),
        "settings.images", [this](bool checked) {
            draft_.images = checked;
            applyStyle();
        });
    images_->setEnabled(resources_.skinReady);

    font_ = makeCheckbox(settingsPanel, UI::Placement::horizontalCenter(NE::Size2{310, 30}),
        "settings.bitmap", [this](bool checked) {
            draft_.bitmapText = checked;
            applyStyle();
        });
    font_->setEnabled(resources_.font.isValid());

    textFiltering_ = makeCheckbox(settingsPanel,
        UI::Placement::horizontalCenter(NE::Size2{310, 30}), "settings.filtering",
        [this](bool checked) {
            draft_.textFiltering = checked;
            applyStyle();
        });

    auto actionRow = settingsPanel->addContainer(
        UI::Placement::horizontalCenter(NE::Size2{436, 60}));
    actionRow->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    makeButton(actionRow, UI::Placement::horizontalCenter(buttonSize(resources_, 240)),
        "settings.apply", [this] { applySettings(); });
    makeButton(actionRow, UI::Placement::horizontalCenter(buttonSize(resources_, 240)),
        "settings.cancel", [this] { closeSettings(); });
}

void Menu::buildPausePage()
{
    pauseScreen_ = std::make_shared<UI::Screen>();

    auto pausePanel = panel(pauseScreen_, NE::Size2{340, 320});

    makeLabel(pausePanel, UI::Placement::horizontalCenter(NE::Size2{310, 30}), "pause.title");
    makeButton(pausePanel, UI::Placement::horizontalCenter(buttonSize(resources_, 230)),
        "pause.resume", [this] { callbacks_.resumeGame(); });
    makeButton(pausePanel, UI::Placement::horizontalCenter(buttonSize(resources_, 230)),
        "pause.settings", [this] { openSettings(); });
    makeButton(pausePanel, UI::Placement::horizontalCenter(buttonSize(resources_, 230)),
        "pause.mainMenu", [this] { callbacks_.goToMainMenu(); });
}

void Menu::buildValueRow(const std::shared_ptr<UI::Container>& panel, std::string titleKey,
    std::shared_ptr<UI::NumericIndicator>& value, const std::function<void(float)>& change)
{
    makeLabel(panel, UI::Placement::horizontalCenter(NE::Size2{320, 24}), std::move(titleKey));

    auto row = panel->addContainer(UI::Placement::horizontalCenter(NE::Size2{320, 41}));
    row->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    makeSymbolButton(row, UI::Placement::horizontalCenter(buttonSize(resources_, 96)), "-",
        [change] { change(-SettingStep); });
    value = row->addNumericIndicator(UI::Placement::horizontalCenter(NE::Size2{96, 41}));
    elements_.text.push_back(value);
    makeSymbolButton(row, UI::Placement::horizontalCenter(buttonSize(resources_, 96)), "+",
        [change] { change(SettingStep); });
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

std::shared_ptr<UI::Label> Menu::makeLabel(const std::shared_ptr<UI::Container>& parent,
    const UI::Placement& placement, std::string key)
{
    std::shared_ptr<UI::Label> element = parent->addLabel(placement);
    elements_.text.push_back(element);
    labelTargets_.push_back(LabelTarget{element, std::move(key)});
    return element;
}

std::shared_ptr<UI::Button> Menu::makeButton(const std::shared_ptr<UI::Container>& parent,
    const UI::Placement& placement, std::string key, std::function<void()> onClick)
{
    std::shared_ptr<UI::Button> element = parent->addButton(placement);
    elements_.buttons.push_back(element);
    elements_.text.push_back(element);
    buttonTargets_.push_back(ButtonTarget{element, std::move(key)});
    subscriptions_.push_back(element->subscribe(UI::EventType::Click, std::move(onClick)));
    return element;
}

std::shared_ptr<UI::Button> Menu::makeSymbolButton(const std::shared_ptr<UI::Container>& parent,
    const UI::Placement& placement, std::string text, std::function<void()> onClick)
{
    std::shared_ptr<UI::Button> element = parent->addButton(placement, std::move(text));
    elements_.buttons.push_back(element);
    elements_.text.push_back(element);
    subscriptions_.push_back(element->subscribe(UI::EventType::Click, std::move(onClick)));
    return element;
}

std::shared_ptr<UI::Checkbox> Menu::makeCheckbox(const std::shared_ptr<UI::Container>& parent,
    const UI::Placement& placement, std::string key, std::function<void(bool)> onChanged)
{
    std::shared_ptr<UI::Checkbox> element = parent->addCheckbox(placement);
    elements_.checkboxes.push_back(element);
    elements_.text.push_back(element);
    checkboxTargets_.push_back(CheckboxTarget{element, std::move(key)});
    subscriptions_.push_back(element->subscribe(UI::EventType::Change,
        [changed = std::move(onChanged)](const UI::Event& event) { changed(event.checked); }));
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
