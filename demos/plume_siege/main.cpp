#include "app/application.h"
#include "app/entry_point.h"
#include "app/events.h"
#include "app/input.h"
#include "app/platform.h"
#include "assets.h"
#include "audio.h"
#include "core/resources.h"
#include "graphics/renderer.h"
#include "gui/context.h"
#include "gui/element.h"
#include "world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace
{
namespace NE = NeuexpEngine;
namespace UI = NE::Gui;

constexpr char WindowTitle[] = "Amber Siege";
constexpr int WindowWidth = 1280;
constexpr int WindowHeight = 720;
constexpr int MaxFixedSteps = 5;
// Шаг физики в секундах и его частота для заголовка: 60, 90, 120 или ноль —
// переменный шаг с ограничением dT в 1/60 секунды.
constexpr std::array<float, 4> PhysicsSteps{1.0F / 60.0F, 1.0F / 90.0F, 1.0F / 120.0F, 0};
constexpr std::array<int, 4> PhysicsRates{60, 90, 120, 0};
constexpr std::size_t DefaultPhysicsStep = 1;
constexpr double SoftwareFrameLimit = 100.0;

const char* frameRateModeName(NE::FrameRateMode mode)
{
    switch (mode) {
    case NE::FrameRateMode::VSync:
        return "VSYNC";
    case NE::FrameRateMode::Limit:
        return "LIMIT";
    case NE::FrameRateMode::Unlimited:
        return "UNLIM";
    }
    return "LIMIT";
}
constexpr std::size_t LevelCount = 3;

const NE::Color ClearColor{0.16F, 0.42F, 0.78F, 1.0F};
const NE::Color PanelFill{0.08F, 0.13F, 0.21F, 0.84F};
const NE::Color PanelBorder{0.38F, 0.62F, 0.85F, 0.95F};
const NE::Color OverlayDim{0.03F, 0.05F, 0.10F, 0.56F};

struct LevelMeta
{
    const char* title;
    const char* file;
};

constexpr std::array<LevelMeta, LevelCount> Levels{{
    {u8"1. ВРАТА БАСТИОНА", "plume_siege/level1.txt"},
    {u8"2. ЛЕДЯНАЯ ПИРАМИДА", "plume_siege/level2.txt"},
    {u8"3. ДВОЙНАЯ ЦИТАДЕЛЬ", "plume_siege/level3.txt"},
}};

class PlumeSiegeApplication final : public NE::Application
{
private:
    bool onStart(Platform::Error& error) override;
    void buildGui();
    void openLevelMenu();
    void closeLevelMenu();
    void refreshLevelMenu();
    bool startLevel(std::size_t index);
    void togglePause();
    void restartMatch();
    void cycleFrameRateMode();
    void cyclePhysicsStep();
    bool refreshTitle(const NE::FrameInfo& frame, Platform::Error& error);
    bool onInput(const NE::FrameInfo& frame, Platform::Error&) override;
    bool onUpdate(const NE::FrameInfo& frame, Platform::Error&) override;
    bool onPrepareFrame(const NE::FrameInfo& frame, Platform::Error& error) override;
    bool onRender(const NE::FrameInfo& frame, Platform::Error& error) override;
    bool onStop(Platform::Error&) override;

    NE::ResourceFiles files;
    PlumeSiege::Assets assets;
    PlumeSiege::BattleWorld world;
    PlumeSiege::Audio audio;
    NE::EventDispatcher dispatcher;
    std::vector<NE::EventSubscription> eventSubs;

    UI::Context gui;
    std::shared_ptr<UI::Screen> hudScreen;
    std::shared_ptr<UI::Screen> modalScreen;
    std::shared_ptr<UI::Screen> levelSelectScreen;
    std::shared_ptr<UI::NumericIndicator> scoreValue;
    std::shared_ptr<UI::Label> levelBadgeLabel;
    std::shared_ptr<UI::Label> statusLabel;
    std::shared_ptr<UI::ProgressBar> destructionBar;
    std::shared_ptr<UI::Label> birdKindLabel;
    std::shared_ptr<UI::Label> modalTitle;
    std::shared_ptr<UI::Label> modalSubtitle;
    std::shared_ptr<UI::Container> modalPauseHint;
    std::shared_ptr<UI::Label> modalPauseHintFirst;
    std::shared_ptr<UI::Label> modalPauseHintSecond;
    std::shared_ptr<UI::Button> modalResume;
    std::shared_ptr<UI::Button> modalNextLevel;
    std::array<std::shared_ptr<UI::Button>, LevelCount> levelButtons;
    std::array<std::shared_ptr<UI::Label>, LevelCount> levelScoreLabels;
    std::shared_ptr<UI::Label> totalScoreLabel;
    std::vector<UI::Subscription> subs;

    std::size_t currentLevel = 0;
    std::array<bool, LevelCount> unlockedLevels{true, false, false};
    std::array<int, LevelCount> bestScores{0, 0, 0};
    bool resultModalShown = false;
    bool titleDirty = true;
    int displayedFps = 0;
    std::size_t physicsStepIndex = DefaultPhysicsStep;
};

bool PlumeSiegeApplication::onStart(Platform::Error& error)
{
    if (!initializeRenderer(error)) {
        return false;
    }
    NE::ResourceError resourceError;
    if (!files.initialize(resourceError)
        || !assets.load(renderer(), files, resourceError)
        || !world.load(files, assets, resourceError, Levels[currentLevel].file)
        || !audio.load(files, resourceError)) {
        error = Platform::Error{WindowTitle, resourceError.message, std::nullopt};
        return false;
    }

    eventSubs.push_back(dispatcher.subscribe(NE::EventType::FocusLost, [this](const NE::Event&) {
        if (!isPaused() && world.phase() == PlumeSiege::MatchPhase::Playing) {
            togglePause();
        }
    }));
    eventSubs.push_back(dispatcher.subscribe(NE::EventType::MouseWheel, [this](const NE::Event& ev) {
        if (world.phase() == PlumeSiege::MatchPhase::Playing && !isPaused() && !gui.modal()) {
            world.adjustZoom(static_cast<float>(ev.wheelY) * 0.08F);
        }
    }));

    buildGui();
    refreshLevelMenu();
    return true;
}

void PlumeSiegeApplication::buildGui()
{
    hudScreen = std::make_shared<UI::Screen>();

    // Верхняя информационная панель (используется отладочный шрифт: style.font пуст).
    auto topBar = hudScreen->addContainer(UI::Placement::sized(NE::Size2{700, 82}, NE::Vector2{14, 12},
        UI::Align::Start, UI::Align::Start, UI::ScaleMode::Inherit));
    topBar->setBackgroundVisible(true);
    topBar->setPointerPolicy(UI::PointerPolicy::Block);
    topBar->style().background = PanelFill;
    topBar->style().border = PanelBorder;
    topBar->layout() = UI::Layout{UI::Flow::Column, 8, 4, UI::Align::Start};

    auto row1 = topBar->addContainer(UI::Placement::sized(NE::Size2{680, 28}));
    row1->layout() = UI::Layout{UI::Flow::Row, 0, 8, UI::Align::Center};

    levelBadgeLabel = row1->addLabel(UI::Placement::sized(NE::Size2{96, 26}), u8"УР. 1/3");
    levelBadgeLabel->style().debugPixel = 2;
    levelBadgeLabel->style().textAlignment = NE::TextAlignment::Left;
    levelBadgeLabel->style().foreground = NE::Color{0.62F, 0.90F, 1.0F, 1.0F};

    auto scoreLabel = row1->addLabel(UI::Placement::sized(NE::Size2{84, 26}), u8"СЧЁТ:");
    scoreLabel->style().debugPixel = 2;
    scoreLabel->style().textAlignment = NE::TextAlignment::Left;

    scoreValue = row1->addNumericIndicator(UI::Placement::sized(NE::Size2{106, 26}));
    scoreValue->style().debugPixel = 2;
    scoreValue->style().textAlignment = NE::TextAlignment::Left;
    scoreValue->style().foreground = NE::Color{1.0F, 0.90F, 0.45F, 1.0F};

    statusLabel = row1->addLabel(UI::Placement::sized(NE::Size2{360, 26}), u8"БОЙЦОВ: 5   ЦЕЛЕЙ: 5/5");
    statusLabel->style().debugPixel = 2;
    statusLabel->style().textAlignment = NE::TextAlignment::Left;

    auto row2 = topBar->addContainer(UI::Placement::sized(NE::Size2{680, 34}));
    row2->layout() = UI::Layout{UI::Flow::Row, 0, 10, UI::Align::Center};

    auto destrTitle = row2->addLabel(UI::Placement::sized(NE::Size2{156, 24}), u8"РАЗРУШЕНИЕ:");
    destrTitle->style().debugPixel = 2;
    destrTitle->style().textAlignment = NE::TextAlignment::Left;

    destructionBar = row2->addProgressBar(UI::Placement::sized(NE::Size2{140, 18}));
    destructionBar->style().background = NE::Color{0.12F, 0.16F, 0.24F, 1.0F};
    destructionBar->style().accent = NE::Color{0.96F, 0.56F, 0.24F, 1.0F};

    birdKindLabel = row2->addLabel(UI::Placement::sized(NE::Size2{354, 24}), u8"ШЕРШЕНЬ: +РЫВОК");
    birdKindLabel->style().debugPixel = 2;
    birdKindLabel->style().textAlignment = NE::TextAlignment::Left;

    // Панель кнопок справа сверху.
    auto actionsBar = hudScreen->addContainer(UI::Placement::sized(NE::Size2{520, 82}, NE::Vector2{-14, 12},
        UI::Align::End, UI::Align::Start, UI::ScaleMode::Inherit));
    actionsBar->setBackgroundVisible(true);
    actionsBar->setPointerPolicy(UI::PointerPolicy::Block);
    actionsBar->style().background = PanelFill;
    actionsBar->style().border = PanelBorder;
    actionsBar->layout() = UI::Layout{UI::Flow::Column, 8, 6, UI::Align::Center};

    auto btnRow = actionsBar->addContainer(UI::Placement::sized(NE::Size2{502, 32}, NE::Vector2{},
        UI::Align::Center, UI::Align::Start, UI::ScaleMode::Inherit));
    btnRow->layout() = UI::Layout{UI::Flow::Row, 0, 6, UI::Align::Center};

    auto makeBtn = [&](const char* title, float width) {
        auto btn = btnRow->addButton(UI::Placement::sized(NE::Size2{width, 30}), title);
        btn->style().images = assets.buttonImages;
        btn->style().debugPixel = 2;
        btn->style().foreground = NE::Color{0.96F, 0.98F, 1.0F, 1.0F};
        return btn;
    };

    auto levelsBtn = makeBtn(u8"УРОВНИ", 98);
    subs.push_back(levelsBtn->subscribe(UI::EventType::Click, [this] {
        openLevelMenu();
    }));

    auto resetCamBtn = makeBtn(u8"ОБЗОР", 94);
    subs.push_back(resetCamBtn->subscribe(UI::EventType::Click, [this] {
        world.resetCameraToAuto();
    }));

    auto restartBtn = makeBtn(u8"ЗАНОВО", 98);
    subs.push_back(restartBtn->subscribe(UI::EventType::Click, [this] {
        restartMatch();
    }));

    auto pauseBtn = makeBtn(u8"ПАУЗА", 92);
    subs.push_back(pauseBtn->subscribe(UI::EventType::Click, [this] {
        togglePause();
    }));

    auto exitBtn = makeBtn(u8"ВЫХОД", 92);
    subs.push_back(exitBtn->subscribe(UI::EventType::Click, [this] {
        requestExit();
    }));

    auto chkRow = actionsBar->addContainer(UI::Placement::sized(NE::Size2{502, 28}, NE::Vector2{},
        UI::Align::Center, UI::Align::Start, UI::ScaleMode::Inherit));
    chkRow->layout() = UI::Layout{UI::Flow::Row, 0, 12, UI::Align::Center};

    auto makeCheck = [&](const char* label, float width, bool initial) {
        auto chk = chkRow->addCheckbox(UI::Placement::sized(NE::Size2{width, 26}), label);
        chk->style().images = assets.checkboxOffImages;
        chk->style().checkedImages = assets.checkboxOnImages;
        chk->style().debugPixel = 2;
        chk->setChecked(initial);
        return chk;
    };

    auto trajChk = makeCheck(u8"ДУГА", 112, true);
    subs.push_back(trajChk->subscribe(UI::EventType::Change, [this](const UI::Event& ev) {
        world.setShowTrajectory(ev.checked);
    }));

    auto physChk = makeCheck(u8"КОЛЛАЙДЕРЫ", 216, false);
    subs.push_back(physChk->subscribe(UI::EventType::Change, [this](const UI::Event& ev) {
        world.setShowDebugPhysics(ev.checked);
    }));

    auto sndChk = makeCheck(u8"ЗВУК", 112, true);
    subs.push_back(sndChk->subscribe(UI::EventType::Change, [this](const UI::Event& ev) {
        audio.setEnabled(ev.checked);
    }));

    // Модальное окно паузы / результата.
    modalScreen = std::make_shared<UI::Screen>();
    auto modalPanel = modalScreen->addContainer(UI::Placement::sized(NE::Size2{440, 290}, NE::Vector2{},
        UI::Align::Center, UI::Align::Center, UI::ScaleMode::Inherit));
    modalPanel->setBackgroundVisible(true);
    modalPanel->setPointerPolicy(UI::PointerPolicy::Block);
    modalPanel->style().background = NE::Color{0.07F, 0.11F, 0.19F, 0.94F};
    modalPanel->style().border = NE::Color{0.55F, 0.80F, 1.0F, 1.0F};
    modalPanel->layout() = UI::Layout{UI::Flow::Column, 16, 10, UI::Align::Center};

    modalTitle = modalPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{400, 34}), u8"ПАУЗА");
    modalTitle->style().debugPixel = 3;

    modalSubtitle = modalPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{400, 40}),
        u8"НАЖМИТЕ ПРОДОЛЖИТЬ ИЛИ R");
    modalSubtitle->style().debugPixel = 2;

    // Две строки подсказки паузы с отдельным шагом: у отладочного шрифта
    // межстрочный интервал фиксированный и слишком тесный для двух строк.
    modalPauseHint = modalPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{400, 40}));
    modalPauseHint->layout() = UI::Layout{UI::Flow::Column, 0, 3, UI::Align::Center};
    modalPauseHintFirst = modalPauseHint->addLabel(
        UI::Placement::horizontalCenter(NE::Size2{400, 16}), u8"P - ПРОДОЛЖИТЬ   R - ЗАНОВО");
    modalPauseHintSecond = modalPauseHint->addLabel(
        UI::Placement::horizontalCenter(NE::Size2{400, 16}), u8"V - FPS   B - PHYS");
    modalPauseHintFirst->style().debugPixel = 2;
    modalPauseHintSecond->style().debugPixel = 2;
    modalPauseHint->setVisible(false);

    modalNextLevel = modalPanel->addButton(UI::Placement::horizontalCenter(NE::Size2{260, 36}),
        u8"СЛЕДУЮЩИЙ УРОВЕНЬ");
    modalNextLevel->style().images = assets.buttonImages;
    modalNextLevel->style().debugPixel = 2;
    modalNextLevel->setVisible(false);
    subs.push_back(modalNextLevel->subscribe(UI::EventType::Click, [this] {
        if (currentLevel + 1 < LevelCount && unlockedLevels[currentLevel + 1]) {
            startLevel(currentLevel + 1);
        }
    }));

    auto modalResumeBtn = modalPanel->addButton(UI::Placement::horizontalCenter(NE::Size2{260, 36}),
        u8"ПРОДОЛЖИТЬ");
    modalResumeBtn->style().images = assets.buttonImages;
    modalResumeBtn->style().debugPixel = 2;
    modalResume = modalResumeBtn;
    subs.push_back(modalResumeBtn->subscribe(UI::EventType::Click, [this] {
        if (isPaused()) {
            togglePause();
        }
    }));

    auto modalRestartBtn = modalPanel->addButton(UI::Placement::horizontalCenter(NE::Size2{260, 36}),
        u8"ИГРАТЬ ЗАНОВО");
    modalRestartBtn->style().images = assets.buttonImages;
    modalRestartBtn->style().debugPixel = 2;
    subs.push_back(modalRestartBtn->subscribe(UI::EventType::Click, [this] {
        restartMatch();
    }));

    auto modalLevelsBtn = modalPanel->addButton(UI::Placement::horizontalCenter(NE::Size2{260, 36}),
        u8"ВЫБОР УРОВНЯ");
    modalLevelsBtn->style().images = assets.buttonImages;
    modalLevelsBtn->style().debugPixel = 2;
    subs.push_back(modalLevelsBtn->subscribe(UI::EventType::Click, [this] {
        openLevelMenu();
    }));

    // Меню выбора уровня (без сохранения на диск: прогресс и рекорды хранятся в памяти сеанса).
    levelSelectScreen = std::make_shared<UI::Screen>();
    auto selectPanel = levelSelectScreen->addContainer(UI::Placement::sized(NE::Size2{580, 320}, NE::Vector2{},
        UI::Align::Center, UI::Align::Center, UI::ScaleMode::Inherit));
    selectPanel->setBackgroundVisible(true);
    selectPanel->setPointerPolicy(UI::PointerPolicy::Block);
    selectPanel->style().background = NE::Color{0.07F, 0.11F, 0.19F, 0.96F};
    selectPanel->style().border = NE::Color{0.55F, 0.80F, 1.0F, 1.0F};
    selectPanel->layout() = UI::Layout{UI::Flow::Column, 16, 12, UI::Align::Center};

    auto selectTitle = selectPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{540, 34}),
        u8"ВЫБОР УРОВНЯ");
    selectTitle->style().debugPixel = 3;

    totalScoreLabel = selectPanel->addLabel(UI::Placement::horizontalCenter(NE::Size2{540, 26}),
        u8"СУММАРНЫЙ СЧЁТ: 0");
    totalScoreLabel->style().debugPixel = 2;
    totalScoreLabel->style().foreground = NE::Color{1.0F, 0.90F, 0.45F, 1.0F};

    for (std::size_t index = 0; index < LevelCount; ++index) {
        auto row = selectPanel->addContainer(UI::Placement::horizontalCenter(NE::Size2{540, 38}));
        row->layout() = UI::Layout{UI::Flow::Row, 0, 12, UI::Align::Center};

        auto btn = row->addButton(UI::Placement::sized(NE::Size2{326, 34}), Levels[index].title);
        btn->style().images = assets.buttonImages;
        btn->style().debugPixel = 2;
        levelButtons[index] = btn;
        subs.push_back(btn->subscribe(UI::EventType::Click, [this, index] {
            if (unlockedLevels[index]) {
                startLevel(index);
            }
        }));

        auto scoreLbl = row->addLabel(UI::Placement::sized(NE::Size2{200, 30}), u8"СЧЁТ: 0");
        scoreLbl->style().debugPixel = 2;
        scoreLbl->style().textAlignment = NE::TextAlignment::Left;
        levelScoreLabels[index] = scoreLbl;
    }

    auto backBtn = selectPanel->addButton(UI::Placement::horizontalCenter(NE::Size2{220, 36}), u8"ЗАКРЫТЬ");
    backBtn->style().images = assets.buttonImages;
    backBtn->style().debugPixel = 2;
    subs.push_back(backBtn->subscribe(UI::EventType::Click, [this] {
        closeLevelMenu();
    }));

    gui.setScreen(hudScreen);
}

void PlumeSiegeApplication::refreshLevelMenu()
{
    int sum = 0;
    for (std::size_t index = 0; index < LevelCount; ++index) {
        sum += bestScores[index];
        const bool unlocked = unlockedLevels[index];
        levelButtons[index]->setEnabled(unlocked);
        if (unlocked) {
            levelButtons[index]->setText(Levels[index].title);
            levelScoreLabels[index]->setText(u8"РЕКОРД: " + std::to_string(bestScores[index]));
            levelScoreLabels[index]->style().foreground = NE::Color{1.0F, 0.90F, 0.45F, 1.0F};
        } else {
            levelButtons[index]->setText(std::string(Levels[index].title) + u8" [ЗАКР]");
            levelScoreLabels[index]->setText(u8"ПРОЙДИТЕ УР. " + std::to_string(index));
            levelScoreLabels[index]->style().foreground = NE::Color{0.62F, 0.68F, 0.78F, 1.0F};
        }
    }
    totalScoreLabel->setText(u8"СУММАРНЫЙ СЧЁТ: " + std::to_string(sum));
}

void PlumeSiegeApplication::openLevelMenu()
{
    refreshLevelMenu();
    setPaused(true);
    gui.setModal(levelSelectScreen);
}

void PlumeSiegeApplication::closeLevelMenu()
{
    if (resultModalShown) {
        gui.setModal(modalScreen);
        return;
    }
    setPaused(false);
    gui.setModal(nullptr);
}

bool PlumeSiegeApplication::startLevel(std::size_t index)
{
    NE::ResourceError err;
    if (!world.loadLevel(files, Levels[index].file, err)) {
        return false;
    }
    currentLevel = index;
    resultModalShown = false;
    setPaused(false);
    gui.setModal(nullptr);
    return true;
}

void PlumeSiegeApplication::togglePause()
{
    if (world.phase() != PlumeSiege::MatchPhase::Playing) {
        return;
    }
    if (gui.modal() == levelSelectScreen) {
        closeLevelMenu();
        return;
    }
    setPaused(!isPaused());
    if (isPaused()) {
        modalTitle->setText(u8"ПАУЗА");
        modalSubtitle->setVisible(false);
        modalPauseHint->setVisible(true);
        modalResume->setVisible(true);
        modalNextLevel->setVisible(false);
        gui.setModal(modalScreen);
    } else {
        gui.setModal(nullptr);
    }
}

void PlumeSiegeApplication::restartMatch()
{
    setPaused(false);
    gui.setModal(nullptr);
    world.reset();
    resultModalShown = false;
}

void PlumeSiegeApplication::cycleFrameRateMode()
{
    const NE::FrameRateMode current = frameRateMode();
    Platform::Error rateError;
    bool success;
    if (current == NE::FrameRateMode::VSync) {
        success = setFrameRateMode(NE::FrameRateMode::Limit, rateError);
    } else if (current == NE::FrameRateMode::Limit && frameRateLimit() > 0) {
        // Если драйвер не даёт выключить VSync, снимаем только программный предел.
        success = setFrameRateMode(NE::FrameRateMode::Unlimited, rateError)
            || setTargetFramesPerSecond(0, rateError);
    } else {
        // При недоступном VSync движок вернётся в Limit с восстановленным пределом.
        success = setTargetFramesPerSecond(SoftwareFrameLimit, rateError)
            && setFrameRateMode(NE::FrameRateMode::VSync, rateError);
    }
    if (!success) {
        Platform::reportError(rateError, false);
        return;
    }
    titleDirty = true;
}

void PlumeSiegeApplication::cyclePhysicsStep()
{
    const std::size_t next = (physicsStepIndex + 1) % PhysicsSteps.size();
    Platform::Error stepError;
    if (!setFixedStepTime(PhysicsSteps[next], stepError)) {
        Platform::reportError(stepError, false);
        return;
    }
    physicsStepIndex = next;
    titleDirty = true;
}

bool PlumeSiegeApplication::refreshTitle(const NE::FrameInfo& frame, Platform::Error& error)
{
    if (frame.fpsUpdated && frame.framesPerSecond > 0) {
        displayedFps = static_cast<int>(std::round(frame.framesPerSecond));
        titleDirty = true;
    }
    if (!titleDirty) {
        return true;
    }
    const int rate = PhysicsRates[physicsStepIndex];
    std::string physics = "VAR";
    if (rate != 0) {
        physics = std::to_string(rate);
    }
    const char* mode = frameRateModeName(frameRateMode());
    if (frameRateMode() == NE::FrameRateMode::Limit && frameRateLimit() == 0) {
        mode = "UNLIM";
    }
    const std::string title = std::string(WindowTitle) + " | " + std::to_string(displayedFps)
        + " FPS | " + mode + " | PHYS " + physics;
    if (!Platform::setWindowTitle(title, error)) {
        return false;
    }
    titleDirty = false;
    return true;
}

bool PlumeSiegeApplication::onInput(const NE::FrameInfo& frame, Platform::Error&)
{
    if (!frame.window.minimized && frame.window.width > 0 && frame.window.height > 0) {
        // Компоновка HUD рассчитана на 1280x720: при масштабе больше 1 панели
        // перекрывают друг друга и перехватывают клики, поэтому UI остаётся пиксельным.
        const float uiScale = 1.0F;
        gui.setViewport(NE::Viewport{0, 0, frame.window.width, frame.window.height}, uiScale);
        NE::CameraError camErr;
        world.prepareView(frame.window.width, frame.window.height, camErr);
    }

    const auto& input = Platform::input();
    for (const NE::Event& ev : input.events()) {
        if (ev.type == NE::EventType::KeyPressed && !ev.repeat) {
            if (ev.key == NE::Key::V) {
                cycleFrameRateMode();
                continue;
            }
            if (ev.key == NE::Key::B) {
                cyclePhysicsStep();
                continue;
            }
        }
        dispatcher.dispatch(ev);
        if (gui.handle(ev)) {
            continue;
        }
        if (ev.type == NE::EventType::KeyPressed && !ev.repeat) {
            if (ev.key == NE::Key::Escape) {
                requestExit();
                return true;
            }
            if (ev.key == NE::Key::R) {
                restartMatch();
                continue;
            }
            if (ev.key == NE::Key::P) {
                togglePause();
                continue;
            }
            if (ev.key == NE::Key::Space && !isPaused()) {
                world.activateFlightAbility();
                continue;
            }
        }

        if (isPaused() || world.phase() != PlumeSiege::MatchPhase::Playing) {
            continue;
        }

        if (ev.type == NE::EventType::MousePressed && ev.button == NE::MouseButton::Left) {
            NE::Vector2 worldPoint;
            if (world.view().screenToWorld(NE::Vector2{static_cast<float>(ev.x),
                    static_cast<float>(ev.y)}, worldPoint)) {
                if (!world.beginPull(worldPoint)) {
                    if (!world.activateFlightAbility()) {
                        world.beginPan(NE::Vector2{static_cast<float>(ev.x), static_cast<float>(ev.y)});
                    }
                }
            }
        } else if (ev.type == NE::EventType::MousePressed && ev.button == NE::MouseButton::Right) {
            world.beginPan(NE::Vector2{static_cast<float>(ev.x), static_cast<float>(ev.y)});
        } else if (ev.type == NE::EventType::MouseMoved) {
            if (world.isPulling()) {
                NE::Vector2 worldPoint;
                if (world.view().screenToWorld(NE::Vector2{static_cast<float>(ev.x),
                        static_cast<float>(ev.y)}, worldPoint)) {
                    world.updatePull(worldPoint);
                }
            } else if (world.isPanning()) {
                world.updatePan(NE::Vector2{static_cast<float>(ev.x), static_cast<float>(ev.y)});
            }
        } else if (ev.type == NE::EventType::MouseReleased
            && (ev.button == NE::MouseButton::Left || ev.button == NE::MouseButton::Right)) {
            world.releasePull();
            world.endPan();
        } else if (ev.type == NE::EventType::MouseCaptureLost || ev.type == NE::EventType::FocusLost) {
            world.releasePull();
            world.endPan();
        }
    }
    return true;
}

bool PlumeSiegeApplication::onUpdate(const NE::FrameInfo& frame, Platform::Error&)
{
    world.update(frame.deltaTime);
    for (const PlumeSiege::Sound sound : world.sounds()) {
        audio.play(sound);
    }
    if (world.phase() != PlumeSiege::MatchPhase::Playing && !resultModalShown) {
        resultModalShown = true;
        modalResume->setVisible(false);
        if (world.phase() == PlumeSiege::MatchPhase::Won) {
            bestScores[currentLevel] = std::max(bestScores[currentLevel], world.score());
            const bool hasNextLevel = currentLevel + 1 < LevelCount;
            if (hasNextLevel) {
                unlockedLevels[currentLevel + 1] = true;
            }
            modalTitle->setText(u8"КРЕПОСТЬ РАЗРУШЕНА!");
            modalNextLevel->setVisible(hasNextLevel);
        } else {
            modalTitle->setText(u8"БОЙЦЫ ЗАКОНЧИЛИСЬ");
            modalNextLevel->setVisible(false);
        }
        refreshLevelMenu();
        modalSubtitle->setText(u8"СЧЁТ: " + std::to_string(world.score())
            + u8"   РЕКОРД: " + std::to_string(bestScores[currentLevel]));
        modalSubtitle->setVisible(true);
        modalPauseHint->setVisible(false);
        gui.setModal(modalScreen);
    }
    return true;
}

bool PlumeSiegeApplication::onPrepareFrame(const NE::FrameInfo& frame, Platform::Error& error)
{
    if (frame.window.minimized) {
        return true;
    }
    if (!refreshTitle(frame, error)) {
        return false;
    }
    NE::CameraError camErr;
    if (!world.prepareView(frame.window.width, frame.window.height, camErr)) {
        error = Platform::Error{WindowTitle, "Cannot calculate camera view.", std::nullopt};
        return false;
    }

    levelBadgeLabel->setText(u8"УР. " + std::to_string(currentLevel + 1) + "/" + std::to_string(LevelCount));
    scoreValue->setValue(world.score(), 0);
    statusLabel->setText(u8"БОЙЦОВ: " + std::to_string(world.remainingBirds())
        + u8"   ЦЕЛЕЙ: " + std::to_string(world.aliveTargets()) + "/"
        + std::to_string(world.totalTargets()));
    destructionBar->setValue(world.destructionPercent() / 100.0F);
    const PlumeSiege::BirdObject* bird = world.currentBird();
    if (!bird) {
        birdKindLabel->setText(u8"БОЕЦ: -");
    } else if (bird->kind() == PlumeSiege::BirdKind::Swift) {
        birdKindLabel->setText(u8"ШЕРШЕНЬ: +РЫВОК");
    } else {
        birdKindLabel->setText(u8"БРОНЕЖУК: +РАСКРУТКА");
    }
    return true;
}

bool PlumeSiegeApplication::onRender(const NE::FrameInfo& frame, Platform::Error& error)
{
    NE::Renderer2D& renderer = this->renderer();
    beginFrame(frame.window.width, frame.window.height, ClearColor);
    world.draw(renderer, assets);

    NE::UiView uiView;
    NE::UiError uiErr;
    if (!NE::UiCanvas{}.createView(NE::Viewport{0, 0, frame.window.width, frame.window.height},
            uiView, uiErr)) {
        error = Platform::Error{WindowTitle, "Cannot create UI view.", std::nullopt};
        return false;
    }
    renderer.setUiView(uiView);
    if (gui.modal()) {
        renderer.drawRectangle(NE::Rect{0, 0, uiView.size.width, uiView.size.height}, OverlayDim);
    }
    const std::string hint = u8"ТЯНИ РОГАТКУ - ВЫСТРЕЛ   ТЯНИ ФОН - ОБЗОР   ПРОБЕЛ - СПОСОБНОСТЬ   КОЛЕСО - ЗУМ   R - ЗАНОВО";
    const float hintPixel = uiView.size.width >= 1220.0F ? 2.0F : 1.0F;
    renderer.drawDebugText(hint,
        NE::Vector2{std::round(uiView.size.width * 0.5F), std::round(uiView.size.height - 24.0F)},
        NE::Color{0.96F, 0.98F, 1.0F, 0.92F}, hintPixel, NE::TextAlignment::Center);

    NE::ResourceError resErr;
    if (!gui.draw(renderer, resErr)) {
        error = Platform::Error{WindowTitle, resErr.message, std::nullopt};
        return false;
    }
    return endFrame(error);
}

bool PlumeSiegeApplication::onStop(Platform::Error&)
{
    audio.shutdown();
    return true;
}
}

int NeuexpEngine::applicationMain()
{
    PlumeSiegeApplication application;
    NE::ApplicationOptions options;
    options.window.width = WindowWidth;
    options.window.height = WindowHeight;
    options.window.minimumWidth = 900;
    options.window.minimumHeight = 540;
    options.window.resizable = true;
    options.window.title = WindowTitle;
    options.targetFramesPerSecond = SoftwareFrameLimit;
    options.frameRateMode = NE::FrameRateMode::VSync;
    options.fixedStepTime = PhysicsSteps[DefaultPhysicsStep];
    options.maxFixedSteps = MaxFixedSteps;
    // Фиксированный шаг ограничен временем самого крупного шага (60 Гц): долг сверх
    // MaxFixedSteps отбрасывается. Переменный шаг дополнительно ограничен 1/60.
    options.maxDeltaTime = PhysicsSteps[0] * static_cast<float>(MaxFixedSteps);
    options.variableStepMaxDeltaTime = 1.0F / 60.0F;

    Platform::Error error;
    if (!application.run(options, error)) {
        Platform::reportError(error);
        return 1;
    }
    return 0;
}
