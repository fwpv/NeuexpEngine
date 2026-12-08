#pragma once

#include "core/camera.h"
#include "gui/context.h"
#include "app/input.h"
#include "graphics/renderer.h"
#include "core/resources.h"
#include "localization/localization.h"
#include "profile.h"
#include "graphics/ui_view.h"
#include "ui_theme.h"

#include <functional>
#include <memory>
#include <vector>

namespace GuiDemo
{
// Игровая сцена: орбита и собственный HUD. Сцена не знает о меню;
// о паузе она сообщает приложению через callback.
class GameScene
{
public:
    // recordTime — сохранённый рекорд времени полёта: сцена показывает его,
    // пока текущий полёт его не превысит.
    GameScene(const UiResources& resources, const NE::Localization& localization,
        std::function<void()> pauseRequested, double recordTime);

    void build();
    void reset();
    void update(float deltaTime);
    bool handle(const NE::Event& event);
    bool setViewport(const NE::Viewport& viewport, float scale);
    // HUD скрывается, пока его перекрывает открытое меню настроек: скрытый
    // экран не рисуется и не принимает ввод.
    void setHudVisible(bool visible);
    bool draw(NE::Renderer2D& renderer, NE::ResourceError& error);
    void applySettings(const Settings& settings, const Controls& controls);
    // Обновляет подписи HUD без пересоздания элементов.
    void retranslate();
    // Лучшее время полёта; приложение сохраняет его в профиле.
    double bestTime() const;

private:
    void drawOrbit(NE::Renderer2D& renderer) const;

    const UiResources& resources_;
    const NE::Localization& localization_;
    std::function<void()> pauseRequested_;

    UI::Context hud_;
    std::shared_ptr<UI::Screen> screen_;
    std::shared_ptr<UI::Label> flightTimeLabel_;
    std::shared_ptr<UI::NumericIndicator> counter_;
    std::shared_ptr<UI::Label> recordLabel_;
    std::shared_ptr<UI::NumericIndicator> recordValue_;
    std::shared_ptr<UI::ProgressBar> progress_;
    std::shared_ptr<UI::Button> pauseButton_;
    std::shared_ptr<UI::Label> resetLabel_;
    std::shared_ptr<UI::Checkbox> orbit_;
    std::shared_ptr<UI::Label> orbitLabel_;
    UiElements elements_;
    std::vector<UI::Subscription> subscriptions_;

    NE::UiView view_;
    Controls controls_;
    double bestTime_ = 0;
    float elapsed_ = 0;
    float spinSpeed_ = 1;
    bool showOrbit_ = true;
};
}
