#include "application.h"
#include "core/math2d.h"
#include "detail/cleanup_error.h"
#include "fixed_step_clock.h"
#include "frame_clock.h"
#include "platform.h"

#include <chrono>
#include <cmath>
#include <exception>
#include <optional>
#include <thread>
#include <utility>

namespace NeuexpEngine
{
namespace
{
using Clock = FrameClock::Clock;
constexpr double FpsIntervalSeconds = 1.0;
constexpr double MinimizedFramesPerSecond = 30.0;

double secondsBetween(Clock::time_point start, Clock::time_point end)
{
    return std::chrono::duration<double>(end - start).count();
}
}

bool Application::run(const ApplicationOptions& options, Platform::Error& error)
{
    error = {};
    if (started) {
        error = Platform::Error{"Application::run", "Application has already been started.", std::nullopt};
        return false;
    }
    if (!std::isfinite(options.maxDeltaTime) || options.maxDeltaTime <= 0 ||
        !std::isfinite(options.variableStepMaxDeltaTime) || options.variableStepMaxDeltaTime < 0 ||
        !std::isfinite(options.targetFramesPerSecond) || options.targetFramesPerSecond < 0 ||
        !std::isfinite(options.fixedStepTime) || options.fixedStepTime < 0 ||
        options.maxFixedSteps < 1) {
        error = Platform::Error{"Application::run", "Invalid frame timing options.", std::nullopt};
        return false;
    }
    started = true;
    // Опции применяются до onStart(), чтобы сеттеры из него не затирались.
    targetFramesPerSecond = options.targetFramesPerSecond;
    fixedStepTime = options.fixedStepTime;
    maxFixedSteps = options.maxFixedSteps;
    fixedStepDirty = false;
    bool success = false;
    bool startAttempted = false;
    try {
        // Отказ initialize() не завершает run(): Platform::shutdown() ниже повторяет
        // автоматическую очистку запуска, если она не удалась.
        if (Platform::initialize(options.window, error)) {
            success = applyFrameRateMode(options.frameRateMode, true, error);
            if (success) {
                startAttempted = true;
                success = onStart(error);
            }
            if (success) {
                success = runFrames(options, error);
            }
        }
    } catch (const std::exception& exception) {
        error = Platform::Error{"Application::run", exception.what(), std::nullopt};
        success = false;
    } catch (...) {
        error = Platform::Error{"Application::run", "Unknown exception in application callback.", std::nullopt};
        success = false;
    }

    if (success) {
        error = {};
    }
    Platform::Error cleanupError;
    try {
        if (startAttempted && !onStop(cleanupError)) {
            Platform::Detail::keepFirstError(error, std::move(cleanupError));
            success = false;
        }
    } catch (const std::exception& exception) {
        Platform::Detail::keepFirstError(error, Platform::Error{"Application::onStop", exception.what(), std::nullopt});
        success = false;
    } catch (...) {
        Platform::Detail::keepFirstError(error, Platform::Error{"Application::onStop", "Unknown exception during cleanup.", std::nullopt});
        success = false;
    }
    graphics.shutdown();
    if (!Platform::shutdown(cleanupError)) {
        Platform::Detail::keepFirstError(error, std::move(cleanupError));
        success = false;
    }
    return success;
}

bool Application::runFrames(const ApplicationOptions& options, Platform::Error& error)
{
    const auto start = Clock::now();
    std::optional<FixedStepClock> fixedClock;
    const auto resetFixedClock = [&] {
        if (fixedStepTime > 0) {
            fixedClock.emplace(fixedStepTime, maxFixedSteps);
        } else {
            fixedClock.reset();
        }
    };
    resetFixedClock();
    const float variableStepMaxDeltaTime = options.variableStepMaxDeltaTime;
    FrameClock frameClock(options.maxDeltaTime, start);
    auto fpsStart = start;
    double presentedFrames = 0;
    FrameInfo frame;
    bool wasPaused = paused;
    bool wasMinimized = false;
    while (!exitRequested) {
        const auto frameStart = Clock::now();
        FrameTimings timings;
        if (!Platform::isCloseRequested() && !Platform::processEvents(error)) {
            return false;
        }
        if (!Platform::windowState(frame.window, error)) {
            return false;
        }
        frame.realTime = secondsBetween(start, frameStart);
        frame.paused = paused || frame.window.minimized;
        if (!onInput(frame, error)) {
            return false;
        }
        if (exitRequested || Platform::isCloseRequested()) {
            break;
        }
        auto stageEnd = Clock::now();
        timings.events = secondsBetween(frameStart, stageEnd);

        // Смена шага из onInput вступает в силу до расчёта обновлений текущего кадра.
        if (fixedStepDirty) {
            resetFixedClock();
            fixedStepDirty = false;
        }

        frame.paused = paused || frame.window.minimized;
        // Первый кадр после продолжения имеет dT=0; накопленный остаток шага
        // тоже сбрасывается, поэтому симуляция не прыгает вперёд.
        if (frame.paused || wasPaused) {
            frameClock.reset(frameStart);
            frame.deltaTime = 0;
            if (fixedClock) {
                fixedClock->reset();
            }
        } else {
            frame.deltaTime = frameClock.tick(frameStart);
            // Переменный шаг ограничивается отдельной настройкой: при нехватке FPS
            // симуляция замедляется, а шаг остаётся мелким.
            if (!fixedClock && variableStepMaxDeltaTime > 0
                && frame.deltaTime > variableStepMaxDeltaTime) {
                frame.deltaTime = variableStepMaxDeltaTime;
            }
        }
        wasPaused = frame.paused;
        // Переменный dT даёт одно обновление за кадр. Фиксированный шаг превращает
        // накопленное время в 0..maxFixedSteps шагов; долг сверх предела отбрасывается.
        int updateCount = 0;
        if (!frame.paused) {
            if (fixedClock) {
                updateCount = fixedClock->advance(frame.deltaTime);
                frame.deltaTime = fixedStepTime;
            } else {
                updateCount = 1;
            }
        }
        frame.updates = updateCount;

        if (frame.window.minimized || wasMinimized) {
            fpsStart = frameStart;
            presentedFrames = 0;
            frame.framesPerSecond = 0;
            frame.fpsUpdated = true;
        }
        wasMinimized = frame.window.minimized;

        const auto updateStart = stageEnd;
        for (int index = 0; index < updateCount; ++index) {
            // Каждый шаг видит игровое время, включающее только выполненные шаги.
            frame.elapsedTime += static_cast<double>(frame.deltaTime);
            if (!onUpdate(frame, error)) {
                return false;
            }
            if (exitRequested) {
                break;
            }
        }
        stageEnd = Clock::now();
        timings.update = secondsBetween(updateStart, stageEnd);
        if (exitRequested) {
            break;
        }

        if (!frame.window.minimized) {
            const auto prepareStart = stageEnd;
            if (!onPrepareFrame(frame, error)) {
                return false;
            }
            stageEnd = Clock::now();
            timings.preparation = secondsBetween(prepareStart, stageEnd);
            if (exitRequested) {
                break;
            }
            const auto renderStart = stageEnd;
            if (!onRender(frame, error)) {
                return false;
            }
            stageEnd = Clock::now();
            timings.rendering = secondsBetween(renderStart, stageEnd);
            if (exitRequested) {
                break;
            }
            const auto presentStart = stageEnd;
            if (!Platform::present(error)) {
                return false;
            }
            stageEnd = Clock::now();
            timings.presentation = secondsBetween(presentStart, stageEnd);
            ++presentedFrames;
        }

        frame.fpsUpdated = false;
        const double fpsElapsed = secondsBetween(fpsStart, stageEnd);
        if (!frame.window.minimized && fpsElapsed >= FpsIntervalSeconds) {
            frame.framesPerSecond = presentedFrames / fpsElapsed;
            frame.fpsUpdated = true;
            fpsStart = stageEnd;
            presentedFrames = 0;
        }

        // Ожидание учитывает все стадии кадра, включая present().
        const double targetFps = frame.window.minimized ? MinimizedFramesPerSecond
            : (frameRateModeValue == FrameRateMode::Limit ? targetFramesPerSecond : 0.0);
        const auto waitStart = Clock::now();
        if (targetFps > 0) {
            const auto targetDuration = std::chrono::duration_cast<Clock::duration>(
                std::chrono::duration<double>(1.0 / targetFps));
            std::this_thread::sleep_until(frameStart + targetDuration);
        }
        const auto frameEnd = Clock::now();
        timings.waiting = secondsBetween(waitStart, frameEnd);
        timings.total = secondsBetween(frameStart, frameEnd);
        frame.timings = timings;
    }
    return true;
}

void Application::setPaused(bool value)
{
    paused = value;
}

bool Application::isPaused() const
{
    return paused;
}

bool Application::setVSync(bool enabled, Platform::Error& error)
{
    if (!Platform::setVSync(enabled, error)) {
        return false;
    }
    verticalSyncEnabled = enabled;
    return true;
}

bool Application::setFrameRateMode(FrameRateMode mode, Platform::Error& error)
{
    return applyFrameRateMode(mode, false, error);
}

FrameRateMode Application::frameRateMode() const
{
    return frameRateModeValue;
}

bool Application::queryVSyncSupport(bool& supported, Platform::Error& error) const
{
    return Platform::queryVSyncSupport(supported, error);
}

bool Application::applyFrameRateMode(FrameRateMode mode, bool forceDisable, Platform::Error& error)
{
    if (mode == FrameRateMode::VSync) {
        if (setVSync(true, error)) {
            frameRateModeValue = FrameRateMode::VSync;
            return true;
        }
        // VSync недоступен: работаем программным пределом.
        error = {};
        frameRateModeValue = FrameRateMode::Limit;
        return true;
    }
    if (forceDisable || verticalSyncEnabled) {
        Platform::Error disableError;
        const bool disabled = setVSync(false, disableError);
        // Предел работает и с включённым VSync: он лишь дополнительно ограничивает кадр.
        if (!disabled && mode == FrameRateMode::Unlimited) {
            error = disableError;
            return false;
        }
    }
    frameRateModeValue = mode;
    return true;
}

bool Application::setTargetFramesPerSecond(double framesPerSecond, Platform::Error& error)
{
    if (!std::isfinite(framesPerSecond) || framesPerSecond < 0) {
        error = Platform::Error{"Application::setTargetFramesPerSecond",
            "Frame rate must be finite and non-negative.", std::nullopt};
        return false;
    }
    targetFramesPerSecond = framesPerSecond;
    return true;
}

bool Application::setFixedStepTime(float seconds, Platform::Error& error)
{
    if (!std::isfinite(seconds) || seconds < 0) {
        error = Platform::Error{"Application::setFixedStepTime",
            "Fixed step must be finite and non-negative.", std::nullopt};
        return false;
    }
    if (seconds == fixedStepTime) {
        return true;
    }
    fixedStepTime = seconds;
    fixedStepDirty = true;
    return true;
}

void Application::requestExit()
{
    exitRequested = true;
}

bool Application::onStart(Platform::Error&)
{
    return true;
}

Renderer2D& Application::renderer()
{
    return graphics;
}

bool Application::initializeRenderer(Platform::Error& error)
{
    RenderError renderError;
    const bool success = graphics.initialize(renderError);
    return rendererResult("Renderer2D::initialize", success, renderError, error);
}

void Application::beginFrame(int width, int height, Color clear)
{
    graphics.beginFrame(width, height, clear);
}

bool Application::endFrame(Platform::Error& error)
{
    RenderError renderError;
    const bool success = graphics.endFrame(renderError);
    return rendererResult("Renderer2D::endFrame", success, renderError, error);
}

bool Application::rendererResult(const char* operation, bool success, RenderError error, Platform::Error& result) const
{
    result = {};
    if (!success) {
        result = {operation, renderErrorMessage(error), std::nullopt};
    }
    return success;
}

bool Application::onInput(const FrameInfo&, Platform::Error&)
{
    return true;
}

bool Application::onUpdate(const FrameInfo&, Platform::Error&)
{
    return true;
}

bool Application::onPrepareFrame(const FrameInfo&, Platform::Error&)
{
    return true;
}

bool Application::onStop(Platform::Error&)
{
    return true;
}
}
