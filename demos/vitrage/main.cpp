#include "game.h"
#include "profile.h"

#include "app/application.h"
#include "app/entry_point.h"
#include "app/platform.h"
#include "core/resources.h"

#include <filesystem>
#include <string>
#include <utility>

namespace
{
constexpr char WindowTitle[] = "VITRAGE";
constexpr float FixedStep = 1.0F / 120.0F;
constexpr int MaximumFixedSteps = 8;
constexpr double TargetFramesPerSecond = 120.0;
}

int NeuexpEngine::applicationMain()
{
    Vitrage::Profile profile;
    std::filesystem::path profilePath;
    std::string startupProblem;
    bool profileWritable = true;

    std::filesystem::path executableDir;
    NeuexpEngine::ResourceError pathError;
    if (!NeuexpEngine::executableDirectory(executableDir, pathError)) {
        startupProblem = pathError.message;
        profileWritable = false;
    } else {
        profilePath = executableDir / Vitrage::ProfileFileName;
        std::string error;
        if (!Vitrage::loadProfile(profilePath, profile, error)) {
            startupProblem = error;
            profileWritable = false;
        }
    }

    Vitrage::Game game(profile, profilePath, std::move(startupProblem), profileWritable);
    NeuexpEngine::ApplicationOptions options;
    options.window.title = WindowTitle;
    options.window.width = Vitrage::DefaultWindowWidth;
    options.window.height = Vitrage::DefaultWindowHeight;
    options.window.minimumWidth = Vitrage::MinimumWindowWidth;
    options.window.minimumHeight = Vitrage::MinimumWindowHeight;
    options.fixedStepTime = FixedStep;
    options.maxFixedSteps = MaximumFixedSteps;
    options.frameRateMode = NeuexpEngine::FrameRateMode::Limit;
    options.targetFramesPerSecond = TargetFramesPerSecond;

    Platform::Error error;
    if (!game.run(options, error)) {
        Platform::reportError(error);
        return 1;
    }
    return 0;
}
