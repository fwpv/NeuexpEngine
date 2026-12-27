#pragma once

#include "core/math2d.h"
#include "graphics/renderer.h"
#include "platform.h"

namespace NeuexpEngine
{
// Политика частоты кадров: ждать VSync, ждать программный предел или не ждать вовсе.
enum class FrameRateMode
{
    // Ждать вертикальную синхронизацию; если платформа её не поддерживает, режим
    // переходит в Limit с текущим программным пределом.
    VSync,
    // Программный предел действует, даже если платформа не может отключить VSync.
    Limit,
    // VSync выключен, программного ожидания нет.
    Unlimited
};

struct ApplicationOptions
{
    Platform::WindowOptions window;
    // Верхняя граница dT кадра: после задержки, паузы или свёртывания кадр не длиннее.
    float maxDeltaTime = 0.08F;
    // Дополнительная верхняя граница dT для переменного шага: одно обновление за кадр
    // получает не больше этого времени, поэтому при нехватке FPS симуляция замедляется
    // вместе с отрисовкой. Ноль использует только maxDeltaTime.
    float variableStepMaxDeltaTime = 0;
    // Политика частоты кадров; VSync при недоступности откатывается в Limit.
    FrameRateMode frameRateMode = FrameRateMode::Limit;
    // Программный предел FPS для режимов Limit; ноль отключает ограничение.
    double targetFramesPerSecond = 120.0;
    // Ноль оставляет переменный dT: одно обновление на кадр. Положительное значение
    // задаёт общий фиксированный шаг обновления и физики; за кадр выполняется
    // от нуля до maxFixedSteps таких шагов.
    float fixedStepTime = 0;
    // Верхняя граница числа фиксированных шагов за кадр. Время сверх неё отбрасывается:
    // после задержки симуляция замедляется, а не догоняет потерянное бесконечно.
    int maxFixedSteps = 5;
};

// Длительности частей предыдущего завершённого кадра в секундах.
struct FrameTimings
{
    double events = 0;
    double update = 0;
    double preparation = 0;
    double rendering = 0;
    double presentation = 0;
    double waiting = 0;
    double total = 0;
};

struct FrameInfo
{
    Platform::WindowState window;
    float deltaTime = 0;
    // Число вызовов onUpdate за кадр: 1 при переменном dT, до maxFixedSteps при
    // фиксированном шаге и 0 на паузе и при свёрнутом окне.
    int updates = 0;
    // Игровое время накапливает выполненные шаги и не идёт во время паузы.
    double elapsedTime = 0;
    // Реальное время с начала цикла, включая паузы и сворачивание.
    double realTime = 0;
    double framesPerSecond = 0;
    bool fpsUpdated = false;
    bool paused = false;
    FrameTimings timings;
};

// Однопоточный цикл одного окна. Объект приложения рассчитан на один run().
class Application
{
public:
    virtual ~Application() = default;

    // false означает ошибку; возвращается первая причина отказа.
    // Дополнительные ошибки очистки выводятся в stderr без диалогов.
    // Очистка приложения выполняется до уничтожения контекста OpenGL, в том числе
    // при отказе onStart(). Отказ Platform::initialize() не отменяет очистку:
    // вариант shutdown() повторяет её, если автоматическая очистка запуска не удалась.
    // error очищается перед запуском.
    bool run(const ApplicationOptions& options, Platform::Error& error);

    // Явная пауза независима от автоматической паузы свёрнутого окна.
    // Изменения из onInput() применяются к обновлению текущего кадра.
    void setPaused(bool paused);
    bool isPaused() const;
    // Переключает политику частоты кадров: VSync, программный предел или без ожидания.
    // Если VSync недоступен, режим становится Limit; фактическое значение возвращает
    // frameRateMode(). Вызов из onInput() применяется к текущему кадру.
    // Если выключить VSync не удалось, Unlimited отклоняется без смены режима.
    bool setFrameRateMode(FrameRateMode mode, Platform::Error& error);
    FrameRateMode frameRateMode() const;
    // Сообщает, доступна ли вертикальная синхронизация, не меняя режим кадров;
    // отвечает на вопрос, можно ли предлагать её пользователю.
    // false — ошибка запроса к платформе; supported в этом случае не определён.
    bool queryVSyncSupport(bool& supported, Platform::Error& error) const;
    // Меняет программный предел FPS для режима Limit; ноль отключает ограничение.
    bool setTargetFramesPerSecond(double framesPerSecond, Platform::Error& error);
    // Настроенный программный предел, независимо от текущего режима кадров.
    double frameRateLimit() const { return targetFramesPerSecond; }
    // Меняет фиксированный шаг во время run(); ноль включает переменный dT.
    // Вызов из onInput применяется к текущему кадру, из onUpdate — к следующему.
    bool setFixedStepTime(float seconds, Platform::Error& error);
    // Завершение после текущего обработчика, без следующих стадий кадра.
    void requestExit();

private:
    bool runFrames(const ApplicationOptions& options, Platform::Error& error);
    bool rendererResult(const char* operation, bool success, RenderError error, Platform::Error& result) const;

    Renderer2D graphics;
    bool paused = false;
    bool exitRequested = false;
    bool started = false;
    double targetFramesPerSecond = 120.0;
    float fixedStepTime = 0;
    int maxFixedSteps = 5;
    bool fixedStepDirty = false;
    FrameRateMode frameRateModeValue = FrameRateMode::VSync;

protected:
    // Рендерер принадлежит приложению. initialize() вызывается из onStart(); после
    // onStop() цикл автоматически вызывает shutdown(), пока контекст ещё существует.
    Renderer2D& renderer();
    // Инициализация и завершение кадра переводят RenderError в ошибку приложения.
    bool initializeRenderer(Platform::Error& error);
    // Пара beginFrame/endFrame управляет кадром renderer(); показ выполняет цикл.
    // Ошибки начала и рисования возвращаются при завершении кадра.
    void beginFrame(int width, int height, Color clear);
    bool endFrame(Platform::Error& error);
    virtual bool onStart(Platform::Error& error);
    // Вызывается и на паузе, и при сворачивании. deltaTime и elapsedTime здесь
    // относятся к предыдущему обновлению; текущий dT вычисляется после onInput().
    virtual bool onInput(const FrameInfo& frame, Platform::Error& error);
    virtual bool onUpdate(const FrameInfo& frame, Platform::Error& error);
    // Подготовка отображения: расчёт видов, обновление заголовка и прочие действия
    // перед рисованием. Вызывается и на явной паузе, но не при сворачивании.
    virtual bool onPrepareFrame(const FrameInfo& frame, Platform::Error& error);
    // Формирование и завершение кадра рендерера. После успешного возврата цикл
    // показывает кадр. Вызывается после onPrepareFrame, в том числе на явной паузе.
    virtual bool onRender(const FrameInfo& frame, Platform::Error& error) = 0;
    virtual bool onStop(Platform::Error& error);
};
}
