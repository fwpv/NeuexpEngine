#include "game.h"
#include "profile.h"

#include "app/application.h"
#include "app/entry_point.h"
#include "app/platform.h"
#include "storage/storage_error.h"
#include "storage/user_data.h"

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

    std::filesystem::path dataDirectory;
    NeuexpEngine::StorageError storageError;
    if (!NeuexpEngine::userDataDirectory(Vitrage::ApplicationDirectory, dataDirectory, storageError)) {
        startupProblem = storageError.message;
        profileWritable = false;
    } else {
        profilePath = dataDirectory / Vitrage::ProfileFileName;
        std::string error;
        if (!Vitrage::loadProfile(profilePath, profile, error)) {
            startupProblem = error;
            profileWritable = false;
        }
    }

    Vitrage::Game game(profile, profilePath, std::move(startupProblem), profileWritable);
    NeuexpEngine::ApplicationOptions options;
    options.window.title = WindowTitle;
    options.window.width = profile.windowWidth;
    options.window.height = profile.windowHeight;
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
