#include "app/application.h"
#include "app/events.h"
#include "application_runtime.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
using ApplicationTest::advance;
using ApplicationTest::require;
using ApplicationTest::requireNear;
using ApplicationTest::runtime;
using NeuexpEngine::FrameInfo;
using NeuexpEngine::FrameRateMode;
using std::chrono::milliseconds;

struct CapturedFrame
{
    int number;
    FrameInfo info;
};

class ProbeApplication final : public NeuexpEngine::Application
{
public:
    std::string failureStage;
    bool throwFailure = false;
    bool throwUnknown = false;
    bool stopFails = false;
    bool stopThrows = false;
    bool stopThrowsUnknown = false;
    std::string exitStage;
    std::function<void(ProbeApplication&, const FrameInfo&)> inputAction;
    std::vector<CapturedFrame> inputs;
    std::vector<CapturedFrame> updates;
    std::vector<CapturedFrame> prepared;
    std::vector<CapturedFrame> rendered;

private:
    bool stage(const char* name, Platform::Error& error)
    {
        runtime.calls.emplace_back(name);
        require(runtime.initialized, "Callback ran outside platform lifetime.");
        if (failureStage == name) {
            if (throwUnknown) {
                throw 7;
            }
            if (throwFailure) {
                throw std::runtime_error("Callback exception.");
            }
            error = {name, "Callback failure.", 19};
            return false;
        }
        if (exitStage == name) {
            requestExit();
        }
        return true;
    }

    bool onStart(Platform::Error& error) override
    {
        return stage("start", error);
    }

    bool onInput(const FrameInfo& frame, Platform::Error& error) override
    {
        inputs.push_back({ runtime.polls, frame });
        if (!stage("input", error)) {
            return false;
        }
        if (inputAction) {
            inputAction(*this, frame);
        }
        advance(milliseconds(2));
        return true;
    }

    bool onUpdate(const FrameInfo& frame, Platform::Error& error) override
    {
        updates.push_back({ runtime.polls, frame });
        advance(milliseconds(3));
        return stage("update", error);
    }

    bool onPrepareFrame(const FrameInfo& frame, Platform::Error& error) override
    {
        prepared.push_back({ runtime.polls, frame });
        advance(milliseconds(4));
        return stage("prepare", error);
    }

    bool onRender(const FrameInfo& frame, Platform::Error& error) override
    {
        rendered.push_back({ runtime.polls, frame });
        advance(milliseconds(5));
        return stage("render", error);
    }

    bool onStop(Platform::Error& error) override
    {
        runtime.calls.emplace_back("stop");
        require(runtime.initialized, "Application cleanup ran after platform shutdown.");
        if (stopThrowsUnknown) {
            throw 9;
        }
        if (stopThrows) {
            throw std::runtime_error("Cleanup exception.");
        }
        if (stopFails) {
            error = {"stop", "Application cleanup failure.", 31};
            return false;
        }
        return true;
    }
};

NeuexpEngine::ApplicationOptions options()
{
    NeuexpEngine::ApplicationOptions result;
    result.targetFramesPerSecond = 0;
    return result;
}

const FrameInfo& captured(const std::vector<CapturedFrame>& frames, int number)
{
    const auto found = std::find_if(frames.begin(), frames.end(), [number](const CapturedFrame& frame) {
        return frame.number == number;
    });
    require(found != frames.end(), "Expected callback was not invoked.");
    return found->info;
}

void requireCalls(const std::vector<std::string>& expected)
{
    require(runtime.calls == expected, "Unexpected application lifecycle order.");
}

void finishOnSecondInput(ProbeApplication& application)
{
    application.inputAction = [](auto& current, const auto&) {
        if (runtime.polls == 2) {
            current.requestExit();
        }
    };
}

void testLifecycle()
{
    ApplicationTest::reset();
    ProbeApplication application;
    finishOnSecondInput(application);
    Platform::Error failure{"old", "Old error.", {}};
    require(application.run(options(), failure), "Normal application failed.");
    require(failure.operation.empty(), "Successful run retained old errors.");
    requireCalls({ "initialize", "vsyncOff", "start", "processEvents", "windowState", "input",
        "update", "prepare", "render", "present", "processEvents", "windowState", "input", "stop", "shutdown" });
    const auto calls = runtime.calls;
    require(!application.run(options(), failure), "Repeated run was accepted.");
    require(runtime.calls == calls && !failure.operation.empty(), "Repeated run touched the platform.");

    for (const std::string exitStage : { "start", "input", "update", "prepare", "render" }) {
        ApplicationTest::reset();
        ProbeApplication exiting;
        exiting.exitStage = exitStage;
        require(exiting.run(options(), failure), "requestExit failed.");
        std::vector<std::string> expected{ "initialize", "vsyncOff", "start" };
        if (exitStage != "start") {
            expected.insert(expected.end(), { "processEvents", "windowState" });
            for (const std::string name : { "input", "update", "prepare", "render" }) {
                expected.push_back(name);
                if (name == exitStage) {
                    break;
                }
            }
        }
        expected.insert(expected.end(), { "stop", "shutdown" });
        requireCalls(expected);
        require(runtime.presents == 0, "An exiting callback was followed by presentation.");
    }
}

void testClosingEvents()
{
    for (int mode = 0; mode < 3; ++mode) {
        ApplicationTest::reset();
        runtime.closeDuringInitialize = mode == 1;
        runtime.events = [mode] {
            NeuexpEngine::Event key;
            key.type = NeuexpEngine::EventType::KeyPressed;
            key.key = NeuexpEngine::Key::A;
            runtime.input.handleEvent(key);
            NeuexpEngine::Event text;
            text.type = NeuexpEngine::EventType::TextInput;
            text.text = "last";
            runtime.input.handleEvent(text);
            if (mode == 2) {
                runtime.window = {};
                ApplicationTest::addEvent(NeuexpEngine::EventType::WindowDestroyed);
            }
            ApplicationTest::addEvent(NeuexpEngine::EventType::CloseRequested);
            runtime.closeRequested = true;
        };
        ProbeApplication application;
        NeuexpEngine::EventDispatcher dispatcher;
        std::vector<NeuexpEngine::EventType> received;
        std::string receivedText;
        auto subscription = dispatcher.subscribe([&](const NeuexpEngine::Event& event) {
            received.push_back(event.type);
            receivedText += event.text;
        });
        application.inputAction = [&](auto&, const auto&) {
            for (const auto& event : Platform::events()) {
                dispatcher.dispatch(event);
            }
        };
        Platform::Error failure;
        require(application.run(options(), failure), "Closing application failed.");
        require(application.inputs.size() == 1, "Closing batch was not delivered exactly once.");
        require(application.updates.empty() && application.prepared.empty() && application.rendered.empty()
            && runtime.presents == 0, "Simulation or rendering continued after close.");
        require(!received.empty() && received.back() == NeuexpEngine::EventType::CloseRequested, "Close event was lost.");
        if (mode == 1) {
            require(runtime.polls == 0, "Startup close batch was overwritten by another event poll.");
        } else {
            require(received[0] == NeuexpEngine::EventType::KeyPressed && received[1] == NeuexpEngine::EventType::TextInput
                && receivedText == "last", "Input preceding close was lost or reordered.");
        }
        if (mode == 2) {
            require(std::find(received.begin(), received.end(), NeuexpEngine::EventType::WindowDestroyed) != received.end(),
                "Window destruction event was lost.");
        }
    }
}

void testPause()
{
    ApplicationTest::reset();
    runtime.events = [] {
        runtime.window.minimized = runtime.polls == 4 || runtime.polls == 7;
    };
    ProbeApplication application;
    application.inputAction = [](auto& current, const auto&) {
        if (runtime.polls == 2) {
            current.setPaused(true);
        }
        if (runtime.polls == 3) {
            advance(milliseconds(1000));
        }
        if (runtime.polls == 5) {
            require(current.isPaused(), "Restoring the window canceled explicit pause.");
        }
        if (runtime.polls == 6) {
            current.setPaused(false);
        }
        if (runtime.polls == 10) {
            current.requestExit();
        }
    };
    Platform::Error failure;
    require(application.run(options(), failure), "Pause scenario failed.");
    require(application.inputs.size() == 10, "Input stopped during pause or minimization.");
    require(application.updates.size() == 4, "Simulation ran while paused.");
    require(application.prepared.size() == 7 && application.rendered.size() == 7 && runtime.presents == 7,
        "Rendering did not follow pause and minimization states.");
    const double pausedTime = captured(application.rendered, 1).elapsedTime;
    for (int number : { 2, 3, 5 }) {
        const auto& frame = captured(application.rendered, number);
        require(frame.paused, "Explicit pause was not published.");
        requireNear(frame.deltaTime, 0);
        requireNear(frame.elapsedTime, pausedTime);
    }
    for (int number : { 6, 8 }) {
        const auto& frame = captured(application.updates, number);
        require(!frame.paused, "Resumed frame remained paused.");
        requireNear(frame.deltaTime, 0);
        requireNear(frame.elapsedTime, pausedTime);
    }
    const auto& running = captured(application.updates, 9);
    require(running.deltaTime > 0 && running.deltaTime <= options().maxDeltaTime, "Clock did not resume normally.");
    require(captured(application.inputs, 6).realTime > captured(application.inputs, 2).realTime,
        "Real time stopped during pause.");
}

void testFixedStep()
{
    ApplicationTest::reset();
    ProbeApplication application;
    application.inputAction = [](auto& current, const auto&) {
        if (runtime.polls == 2) {
            current.setPaused(true);
            advance(milliseconds(500));
        }
        if (runtime.polls == 3) {
            current.setPaused(false);
            advance(milliseconds(500));
        }
        if (runtime.polls == 8) {
            current.requestExit();
        }
    };
    auto config = options();
    config.targetFramesPerSecond = 0;
    config.fixedStepTime = 0.02F;
    config.maxFixedSteps = 3;
    Platform::Error failure;
    require(application.run(config, failure), "Fixed step scenario failed.");
    require(!application.updates.empty(), "Fixed step produced no updates.");
    // Каждое обновление идёт постоянным шагом и наращивает игровое время на его длину.
    for (std::size_t index = 0; index < application.updates.size(); ++index) {
        const FrameInfo& frame = application.updates[index].info;
        requireNear(frame.deltaTime, config.fixedStepTime);
        require(frame.updates >= 1 && frame.updates <= config.maxFixedSteps,
            "Frame updates exceeded the catch-up limit.");
        if (index > 0) {
            requireNear(frame.elapsedTime - application.updates[index - 1].info.elapsedTime,
                config.fixedStepTime);
        }
    }
    const auto countAt = [&application](int polls) {
        return static_cast<int>(std::count_if(application.updates.begin(), application.updates.end(),
            [polls](const CapturedFrame& frame) { return frame.number == polls; }));
    };
    // Пауза не обновляет симуляцию, а продолжение после задержки выполняет не больше
    // предела догоняющих шагов; следующий кадр остаток не догоняет.
    require(countAt(2) == 0 && countAt(3) == 0, "Paused frame ran a fixed step.");
    require(countAt(4) == config.maxFixedSteps, "Long delay was not limited by the catch-up cap.");
    require(countAt(5) == 1 && countAt(6) == 1, "Dropped catch-up time was simulated later.");
    requireNear(application.updates.back().info.elapsedTime,
        static_cast<double>(config.fixedStepTime) * static_cast<double>(application.updates.size()));
    require(application.updates.back().info.updates == 1, "Frame did not report its update count.");
}

void testFixedStepChange()
{
    ApplicationTest::reset();
    ProbeApplication application;
    bool changed = false;
    application.inputAction = [&changed](auto& current, const auto&) {
        if (runtime.polls == 2) {
            Platform::Error error;
            require(current.setFixedStepTime(0.01F, error), "Runtime fixed step change failed.");
            changed = true;
        }
        if (runtime.polls == 5) {
            Platform::Error error;
            require(current.setFixedStepTime(0, error), "Switching to variable step failed.");
        }
        if (runtime.polls == 7) {
            current.requestExit();
        }
    };
    auto config = options();
    config.targetFramesPerSecond = 0;
    config.fixedStepTime = 0.02F;
    config.maxFixedSteps = 3;
    Platform::Error failure;
    require(application.run(config, failure), "Fixed step change scenario failed.");
    require(changed, "Runtime step change was not requested.");
    bool checked = false;
    for (const CapturedFrame& frame : application.updates) {
        if (frame.number >= 2 && frame.number < 5) {
            requireNear(frame.info.deltaTime, 0.01F);
            checked = true;
        }
    }
    require(checked, "Changed fixed step produced no updates.");
}

void testVariableStep()
{
    const auto longFrame = [](ProbeApplication& application) {
        application.inputAction = [](auto& current, const auto&) {
            if (runtime.polls == 2) {
                advance(milliseconds(40));
            }
            if (runtime.polls == 5) {
                current.requestExit();
            }
        };
    };

    ApplicationTest::reset();
    ProbeApplication limited;
    longFrame(limited);
    auto config = options();
    config.maxDeltaTime = 0.1F;
    config.variableStepMaxDeltaTime = 0.03F;
    Platform::Error failure;
    require(limited.run(config, failure), "Variable step limit scenario failed.");
    require(!limited.updates.empty(), "Variable step produced no updates.");
    bool cut = false;
    bool ordinary = false;
    for (const CapturedFrame& frame : limited.updates) {
        require(frame.info.deltaTime <= config.variableStepMaxDeltaTime,
            "Variable step exceeded its limit.");
        cut = cut || std::fabs(frame.info.deltaTime - config.variableStepMaxDeltaTime) < 0.000001F;
        ordinary = ordinary || frame.info.deltaTime < config.variableStepMaxDeltaTime;
    }
    require(cut && ordinary, "Variable step limit did not separate long and normal frames.");

    // Ноль оставляет только общую границу кадра.
    ApplicationTest::reset();
    ProbeApplication unlimited;
    longFrame(unlimited);
    config.variableStepMaxDeltaTime = 0;
    require(unlimited.run(config, failure), "Unlimited variable step scenario failed.");
    float longest = 0;
    for (const CapturedFrame& frame : unlimited.updates) {
        longest = std::max(longest, frame.info.deltaTime);
    }
    require(longest > 0.03F, "Zero variable limit changed the frame delay.");

    // Фиксированный шаг не смотрит на границу переменного шага.
    ApplicationTest::reset();
    ProbeApplication fixed;
    longFrame(fixed);
    config.fixedStepTime = 0.02F;
    config.maxFixedSteps = 3;
    config.variableStepMaxDeltaTime = 0.005F;
    require(fixed.run(config, failure), "Fixed step with variable limit scenario failed.");
    require(!fixed.updates.empty(), "Fixed step produced no updates.");
    for (const CapturedFrame& frame : fixed.updates) {
        requireNear(frame.info.deltaTime, config.fixedStepTime);
    }
}

void testFrameRate()
{
    ApplicationTest::reset();
    ProbeApplication application;
    bool rejected = false;
    application.inputAction = [&rejected](auto& current, const auto&) {
        Platform::Error error;
        if (runtime.polls == 2) {
            require(!current.setTargetFramesPerSecond(-1.0, error), "Negative frame rate was accepted.");
            require(!current.setTargetFramesPerSecond(std::numeric_limits<double>::quiet_NaN(), error),
                "NaN frame rate was accepted.");
            rejected = true;
            require(current.setTargetFramesPerSecond(20.0, error), "Frame rate change failed.");
        }
        if (runtime.polls == 3) {
            require(current.setTargetFramesPerSecond(0.0, error), "Disabling the limiter failed.");
        }
        if (runtime.polls == 5) {
            current.requestExit();
        }
    };
    auto config = options();
    config.targetFramesPerSecond = 0;
    Platform::Error failure;
    require(application.run(config, failure), "Frame rate scenario failed.");
    require(rejected, "Frame rate validation was not exercised.");
    require(runtime.waits == 1, "Runtime frame limiter did not start or stop at the expected frame.");
}

void testFailures()
{
    Platform::Error error;
    for (const std::string name : {"start", "input", "update", "prepare", "render"}) {
        for (int exceptionMode = 0; exceptionMode < 3; ++exceptionMode) {
            ApplicationTest::reset();
            runtime.shutdownFails = true;
            ProbeApplication application;
            application.failureStage = name;
            application.throwFailure = exceptionMode == 1;
            application.throwUnknown = exceptionMode == 2;
            application.stopFails = true;
            require(!application.run(options(), error), "Callback failure was ignored.");
            require(runtime.reportedErrors.size() == 2 && runtime.reportedErrors[0].operation == "stop" && runtime.reportedErrors[1].operation == "shutdown",
                "Cleanup errors replaced or reordered the primary error.");
            require(error.operation == (exceptionMode == 0 ? name : "Application::run"),
                "Wrong primary callback diagnostic.");
            require(!error.message.empty(), "Primary diagnostic has no message.");
            if (exceptionMode == 0) {
                require(error.nativeCode == 19, "Callback native error code was lost.");
            }
            require(runtime.presents == 0, "Callback failure was followed by presentation.");
            require(std::count(runtime.calls.begin(), runtime.calls.end(), "stop") == 1
                && runtime.calls.back() == "shutdown", "Cleanup was skipped or repeated.");
        }
    }
    for (const std::string operation : {"processEvents", "windowState", "present"}) {
        ApplicationTest::reset();
        runtime.failingOperation = operation;
        ProbeApplication application;
        require(!application.run(options(), error), "Platform failure was ignored.");
        require(runtime.reportedErrors.empty() && error.operation == operation && error.nativeCode == 17,
            "Platform error was not preserved.");
        require(runtime.calls[runtime.calls.size() - 2] == "stop" && runtime.calls.back() == "shutdown",
            "Platform failure skipped application cleanup.");
    }
    for (bool unknown : {false, true}) {
        ApplicationTest::reset();
        runtime.shutdownFails = true;
        ProbeApplication application;
        application.exitStage = "input";
        application.stopThrows = !unknown;
        application.stopThrowsUnknown = unknown;
        require(!application.run(options(), error), "Cleanup exception was ignored.");
        require(runtime.reportedErrors.size() == 1 && error.operation == "Application::onStop"
            && runtime.reportedErrors[0].operation == "shutdown", "Cleanup exception prevented platform shutdown.");
    }
    ApplicationTest::reset();
    ProbeApplication cleanup;
    cleanup.exitStage = "input";
    cleanup.stopFails = true;
    require(!cleanup.run(options(), error) && runtime.reportedErrors.empty() && error.operation == "stop",
        "Application cleanup failure was reported as success.");

    ApplicationTest::reset();
    runtime.initializeFails = true;
    ProbeApplication startup;
    require(!startup.run(options(), error), "Platform startup failure was ignored.");
    requireCalls(std::vector<std::string>{"initialize", "shutdown"});
    require(error.operation == "initialize" && error.nativeCode == 11,
        "Startup failure lost its diagnostic.");
    require(runtime.reportedErrors.empty(),
        "Successful cleanup after a startup failure reported an error.");

    // Application повторяет shutdown(), если автоматическая очистка запуска не удалась.
    for (bool retrySucceeds : {false, true}) {
        ApplicationTest::reset();
        runtime.initializeFails = true;
        runtime.shutdownFails = !retrySucceeds;
        ProbeApplication cleanup;
        const bool restarted = cleanup.run(options(), error);
        require(!restarted, "Startup failure with failed cleanup was reported as success.");
        requireCalls(std::vector<std::string>{"initialize", "shutdown"});
        require(error.operation == "initialize" && error.message == "Injected startup failure.",
            "Cleanup error replaced the startup failure.");
        if (retrySucceeds) {
            require(runtime.reportedErrors.empty(),
                "Successful shutdown retry after a startup failure reported an error.");
        } else {
            require(runtime.reportedErrors.size() == 1 && runtime.reportedErrors[0].operation == "shutdown",
                "Repeated cleanup failure was not reported.");
        }
    }

    for (double limit : {-1.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        ApplicationTest::reset();
        ProbeApplication invalid;
        auto config = options();
        config.targetFramesPerSecond = limit;
        require(!invalid.run(config, error) && runtime.calls.empty(), "Invalid FPS touched the platform.");
    }
    for (float maximum : {0.0F, -1.0F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        ApplicationTest::reset();
        ProbeApplication invalid;
        auto config = options();
        config.maxDeltaTime = maximum;
        require(!invalid.run(config, error) && runtime.calls.empty(), "Invalid dT touched the platform.");
    }
    for (float maximum : {-1.0F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        ApplicationTest::reset();
        ProbeApplication invalid;
        auto config = options();
        config.variableStepMaxDeltaTime = maximum;
        require(!invalid.run(config, error) && runtime.calls.empty(),
            "Invalid variable step dT touched the platform.");
    }
    for (float step : {-1.0F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        ApplicationTest::reset();
        ProbeApplication invalid;
        auto config = options();
        config.fixedStepTime = step;
        require(!invalid.run(config, error) && runtime.calls.empty(), "Invalid fixed step touched the platform.");
    }
    ApplicationTest::reset();
    ProbeApplication invalidLimit;
    auto invalidConfig = options();
    invalidConfig.maxFixedSteps = 0;
    require(!invalidLimit.run(invalidConfig, error) && runtime.calls.empty(),
        "Zero catch-up limit touched the platform.");
}

void testFrameRateModes()
{
    Platform::Error failure;
    {
        // До запуска платформа не инициализирована: запрос сообщает ошибку, а не доступность.
        ApplicationTest::reset();
        ProbeApplication query;
        bool supported = true;
        Platform::Error queryError;
        require(!query.queryVSyncSupport(supported, queryError),
            "VSync support was reported outside the platform lifetime.");
    }
    for (bool supported : {true, false}) {
        ApplicationTest::reset();
        runtime.vsyncSupported = supported;
        ProbeApplication application;
        bool queried = false;
        application.inputAction = [&](auto& current, const auto&) {
            if (runtime.polls == 1) {
                bool available = !supported;
                Platform::Error queryError;
                require(current.queryVSyncSupport(available, queryError), "VSync support query failed.");
                require(available == supported, "VSync support query reported the wrong state.");
                queried = true;
            }
            if (runtime.polls == 2) {
                current.requestExit();
            }
        };
        auto config = options();
        config.frameRateMode = FrameRateMode::VSync;
        require(application.run(config, failure), "VSync startup scenario failed.");
        require(queried, "VSync support query was not performed.");
        require(runtime.vsync == supported, "Initial VSync state was not applied.");
        require(application.frameRateMode() == (supported ? FrameRateMode::VSync : FrameRateMode::Limit),
            "VSync mode produced the wrong effective policy.");
        require(runtime.calls[1] == "vsyncOn" && runtime.calls[2] == "start",
            "Frame rate mode was not configured before application startup.");
    }

    ApplicationTest::reset();
    ProbeApplication limited;
    finishOnSecondInput(limited);
    auto config = options();
    config.frameRateMode = FrameRateMode::Limit;
    require(limited.run(config, failure), "Limit startup scenario failed.");
    require(!runtime.vsync && limited.frameRateMode() == FrameRateMode::Limit,
        "Limit did not disable VSync.");
    require(runtime.calls[1] == "vsyncOff" && runtime.calls[2] == "start",
        "Limit was not configured before application startup.");

    ApplicationTest::reset();
    ProbeApplication unlimited;
    finishOnSecondInput(unlimited);
    config.frameRateMode = FrameRateMode::Unlimited;
    config.targetFramesPerSecond = 20;
    require(unlimited.run(config, failure) && !runtime.vsync
        && unlimited.frameRateMode() == FrameRateMode::Unlimited && runtime.waits == 0,
        "Unlimited mode waited or kept VSync.");

    // Предел работает и без возможности выключить VSync: программное ожидание остаётся.
    ApplicationTest::reset();
    runtime.vsync = true;
    runtime.vsyncDisableSupported = false;
    ProbeApplication softwareLimit;
    softwareLimit.inputAction = [](auto& current, const auto&) {
        if (runtime.polls == 1) {
            Platform::Error error;
            require(!current.setFrameRateMode(FrameRateMode::Unlimited, error) && error.operation == "setVSync",
                "Runtime Unlimited ignored failure to disable VSync.");
        } else {
            current.requestExit();
        }
    };
    config.frameRateMode = FrameRateMode::Limit;
    config.targetFramesPerSecond = 20;
    require(softwareLimit.run(config, failure) && softwareLimit.frameRateMode() == FrameRateMode::Limit,
        "Limit required the platform to disable VSync.");
    require(runtime.vsync && runtime.waits == 1, "Software limit did not survive enabled VSync.");

    ApplicationTest::reset();
    runtime.vsyncSupported = false;
    ProbeApplication softwareOnly;
    softwareOnly.inputAction = [](auto& current, const auto&) {
        Platform::Error error;
        if (runtime.polls == 1) {
            require(current.frameRateMode() == FrameRateMode::Limit && current.frameRateLimit() == 20,
                "VSync fallback lost the configured limit.");
            require(!current.setFrameRateMode(FrameRateMode::Unlimited, error)
                && current.setTargetFramesPerSecond(0, error), "Could not remove the software limit.");
        } else if (runtime.polls == 2) {
            require(current.frameRateLimit() == 0 && runtime.waits == 0, "Zero limit still waited.");
            require(current.setTargetFramesPerSecond(20, error)
                && current.setFrameRateMode(FrameRateMode::VSync, error), "Could not restore the limit.");
        } else {
            current.requestExit();
        }
    };
    config.frameRateMode = FrameRateMode::VSync;
    require(softwareOnly.run(config, failure) && softwareOnly.frameRateMode() == FrameRateMode::Limit
        && softwareOnly.frameRateLimit() == 20 && runtime.waits == 1, "Software limit did not resume.");

    ApplicationTest::reset();
    runtime.vsync = true;
    runtime.vsyncDisableSupported = false;
    ProbeApplication noUnlimited;
    config.frameRateMode = FrameRateMode::Unlimited;
    require(!noUnlimited.run(config, failure) && failure.operation == "setVSync",
        "Unlimited accepted a platform that cannot disable VSync.");
}

void testLimiter()
{
    ApplicationTest::reset();
    ProbeApplication application;
    bool sawVsync = false;
    bool sawUnlimited = false;
    bool sawLimit = false;
    application.inputAction = [&](auto& current, const auto&) {
        Platform::Error error;
        if (runtime.polls == 2) {
            require(current.setFrameRateMode(FrameRateMode::VSync, error), "Runtime VSync mode failed.");
            sawVsync = current.frameRateMode() == FrameRateMode::VSync;
        }
        if (runtime.polls == 3) {
            require(current.setFrameRateMode(FrameRateMode::Unlimited, error), "Runtime unlimited mode failed.");
            sawUnlimited = current.frameRateMode() == FrameRateMode::Unlimited;
        }
        if (runtime.polls == 4) {
            require(current.setFrameRateMode(FrameRateMode::Limit, error), "Runtime limit mode failed.");
            sawLimit = current.frameRateMode() == FrameRateMode::Limit;
        }
        if (runtime.polls == 6) {
            current.requestExit();
        }
    };
    auto config = options();
    config.targetFramesPerSecond = 20;
    config.frameRateMode = FrameRateMode::Limit;
    Platform::Error failure;
    require(application.run(config, failure), "Limiter scenario failed.");
    require(sawVsync && sawUnlimited && sawLimit, "Runtime frame rate modes were not applied.");
    require(runtime.waits == 3, "VSync or unlimited mode still waited, or the limit did not resume.");
    requireNear(captured(application.inputs, 2).timings.waiting, 0.029);
    requireNear(captured(application.inputs, 3).timings.waiting, 0);
    requireNear(captured(application.inputs, 4).timings.waiting, 0);
    requireNear(captured(application.inputs, 5).timings.waiting, 0.029);
    requireNear(captured(application.inputs, 6).timings.waiting, 0.029);

    for (double limit : { 0.0, 100.0 }) {
        ApplicationTest::reset();
        ProbeApplication unlimitedFrameRate;
        finishOnSecondInput(unlimitedFrameRate);
        auto settings = options();
        settings.frameRateMode = FrameRateMode::Limit;
        settings.targetFramesPerSecond = limit;
        require(unlimitedFrameRate.run(settings, failure) && runtime.waits == 0,
            "Disabled or expired frame limiter requested a wait.");
    }
    ApplicationTest::reset();
    ProbeApplication initiallySynchronized;
    finishOnSecondInput(initiallySynchronized);
    config.frameRateMode = FrameRateMode::VSync;
    require(initiallySynchronized.run(config, failure) && runtime.waits == 0,
        "Initial VSync did not suppress the software limiter.");

    for (bool synchronized : { false, true }) {
        ApplicationTest::reset();
        runtime.events = [] { runtime.window.minimized = runtime.polls == 2; };
        ProbeApplication minimized;
        minimized.inputAction = [](auto& current, const auto&) {
            if (runtime.polls == 4) {
                current.requestExit();
            }
        };
        auto settings = options();
        settings.frameRateMode = synchronized ? FrameRateMode::VSync : FrameRateMode::Limit;
        require(minimized.run(settings, failure), "Minimized limiter failed.");
        require(runtime.waits == 1 && runtime.presents == 2, "Minimized polling depended on VSync or drew a frame.");
        require(captured(minimized.inputs, 3).timings.waiting > 0, "Minimized loop performed busy waiting.");
    }
}

void testStatistics()
{
    ApplicationTest::reset();
    runtime.events = [] { runtime.window.minimized = runtime.polls >= 13 && runtime.polls <= 15; };
    ProbeApplication application;
    bool measuredDuringPause = false;
    bool measuredAfterRestore = false;
    application.inputAction = [&](auto& current, const FrameInfo& frame) {
        if (runtime.polls == 5) {
            current.setPaused(true);
        }
        if (runtime.polls == 17) {
            current.setPaused(false);
        }
        if (frame.fpsUpdated && frame.framesPerSecond > 0) {
            require(frame.framesPerSecond > 5 && frame.framesPerSecond < 20, "FPS used simulation time or invalid frame count.");
            measuredDuringPause = measuredDuringPause || current.isPaused();
            measuredAfterRestore = measuredAfterRestore || runtime.polls > 17;
        }
        if (runtime.polls == 29) {
            current.requestExit();
        }
    };
    auto config = options();
    config.targetFramesPerSecond = 10;
    config.maxDeltaTime = 0.01F;
    Platform::Error failure;
    require(application.run(config, failure), "Statistics scenario failed.");
    require(measuredDuringPause && measuredAfterRestore, "FPS sampling stopped on pause or after restore.");
    const auto& reset = captured(application.prepared, 16);
    require(reset.fpsUpdated && reset.framesPerSecond == 0, "Restoration retained an old FPS sample.");
    const auto& first = captured(application.inputs, 1).timings;
    requireNear(first.total, 0);
    const auto& timing = captured(application.inputs, 2).timings;
    requireNear(timing.events, 0.003);
    requireNear(timing.update, 0.003);
    requireNear(timing.preparation, 0.004);
    requireNear(timing.rendering, 0.005);
    requireNear(timing.presentation, 0.006);
    requireNear(timing.waiting, 0.079);
    requireNear(timing.total, 0.1);
    for (const auto& frame : application.updates) {
        require(frame.info.deltaTime <= config.maxDeltaTime, "Frame delay exceeded the simulation limit.");
    }
}
}

int main(int argumentCount, char** arguments)
{
    try {
        require(argumentCount == 2, "Expected an application test group.");
        const std::string group = arguments[1];
        if (group == "lifecycle") {
            testLifecycle();
            testClosingEvents();
        } else if (group == "pause") {
            testPause();
        } else if (group == "failures") {
            testFailures();
        } else if (group == "frame_rate_mode") {
            testFrameRateModes();
        } else if (group == "limiter") {
            testLimiter();
        } else if (group == "statistics") {
            testStatistics();
        } else if (group == "fixed_step") {
            testFixedStep();
        } else if (group == "fixed_step_change") {
            testFixedStepChange();
        } else if (group == "variable_step") {
            testVariableStep();
        } else if (group == "frame_rate") {
            testFrameRate();
        } else {
            throw std::runtime_error("Unknown application test group.");
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
