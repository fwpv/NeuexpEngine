#include "app/platform.h"
#include "vsync_driver.h"

#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace VSyncTest
{
Driver driver;

void reset()
{
    driver = {};
}

void require(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}
}

namespace
{
void runCommonCases()
{
    using namespace VSyncTest;
    Platform::Error error;
    reset();
    require(Platform::setVSync(true, error) && driver.interval == 1 && driver.calls == 1,
        "Enabling VSync did not request interval 1.");
    require(Platform::setVSync(false, error) && driver.interval == 0 && driver.calls == 2,
        "Disabling VSync did not request interval 0.");
    driver.fail = true;
    require(!Platform::setVSync(true, error) && driver.interval == 0 && driver.calls == 3,
        "Driver failure was ignored or changed the active interval.");
    require(!error.operation.empty() && !error.message.empty() && error.nativeCode.has_value(),
        "Driver failure lost its native diagnostic.");
    driver.fail = false;
    require(Platform::setVSync(true, error) && driver.interval == 1,
        "A previous driver failure prevented recovery.");

    for (Support support : { Support::Unavailable, Support::SimilarName }) {
        reset();
        driver.support = support;
        require(!Platform::setVSync(true, error) && driver.calls == 0 && !error.message.empty(),
            "Unavailable extension was used.");
        require(!Platform::setVSync(false, error) && driver.calls == 0,
            "Disabling unsupported VSync was reported as successful.");
    }
    reset();
    driver.missingFunction = true;
    require(!Platform::setVSync(true, error) && driver.calls == 0,
        "Missing extension entry point was used.");
    reset();
    driver.nullStrings = true;
    require(!Platform::setVSync(true, error) && driver.calls == 0,
        "Null extension string was treated as support.");
}

void runSupportCases()
{
    using namespace VSyncTest;
    Platform::Error error;
    bool supported = false;
    reset();
    require(Platform::queryVSyncSupport(supported, error) && supported,
        "Available VSync control was not reported.");
    require(Platform::setVSync(true, error) && driver.calls == 1 && driver.interval == 1,
        "Enabling VSync for the support case failed.");
    require(Platform::queryVSyncSupport(supported, error) && supported && driver.calls == 1
        && driver.interval == 1, "The support query changed the interval or lost the active mode.");

    for (Support support : { Support::Unavailable, Support::SimilarName }) {
        reset();
        driver.support = support;
        require(Platform::queryVSyncSupport(supported, error) && !supported && driver.calls == 0,
            "An unavailable extension was reported as VSync support.");
    }
    reset();
    driver.missingFunction = true;
    require(Platform::queryVSyncSupport(supported, error) && !supported && driver.calls == 0,
        "A missing extension entry point was reported as VSync support.");
    reset();
    driver.nullStrings = true;
    require(Platform::queryVSyncSupport(supported, error) && !supported && driver.calls == 0,
        "A null extension string was reported as VSync support.");
}
}

int main()
{
    Platform::Error failure;
    bool passed = false;
    try {
        Platform::Error error;
        VSyncTest::require(!Platform::setVSync(true, error) && VSyncTest::driver.calls == 0,
            "VSync was available before platform initialization.");
        bool supported = true;
        VSyncTest::require(!Platform::queryVSyncSupport(supported, error),
            "VSync support was reported before platform initialization.");
#ifndef _WIN32
        const char* display = std::getenv("DISPLAY");
        if (!display || !*display) {
            std::cout << "Platform VSync tests require an X11 display.\n";
            return 77;
        }
#endif
        Platform::WindowOptions options;
        options.title = "Engine VSync test";
        options.width = 320;
        options.height = 240;
        if (!Platform::initialize(options, failure)) {
            if (!failure.operation.empty()) {
                const auto& startupError = failure;
                Platform::reportError(startupError, false);
            }
            throw std::runtime_error("VSync test platform initialization failed.");
        }
        runCommonCases();
        runSupportCases();
        VSyncTest::runPlatformCases();
        passed = true;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }
    Platform::shutdown(failure);
    if (!failure.operation.empty()) {
        Platform::reportError(failure, false);
    }
    Platform::Error error;
    const int calls = VSyncTest::driver.calls;
    if (Platform::setVSync(false, error) || VSyncTest::driver.calls != calls) {
        std::cerr << "VSync remained available after shutdown.\n";
        passed = false;
    }
    bool supported = true;
    if (Platform::queryVSyncSupport(supported, error)) {
        std::cerr << "VSync support remained available after shutdown.\n";
        passed = false;
    }
    return passed && failure.operation.empty() ? 0 : 1;
}
