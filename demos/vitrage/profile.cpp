#include "profile.h"

#include "storage/data_file.h"

#include <cstddef>
#include <filesystem>
#include <limits>
#include <string>
#include <utility>

namespace Vitrage
{
namespace
{
constexpr int MaximumWindowSize = 65535;

std::string scoreKey(int level)
{
    return "best_" + std::to_string(level);
}

bool validLanguage(const std::string& language)
{
    return language == "ru" || language == "en";
}
}

bool loadProfile(const std::filesystem::path& path, Profile& profile, std::string& error)
{
    error.clear();
    NeuexpEngine::DataFile file;
    NeuexpEngine::StorageError storageError;
    if (!file.load(path, storageError)) {
        error = storageError.message;
        return false;
    }

    Profile candidate;
    if (!file.readInteger("window", "width", candidate.windowWidth, MinimumWindowWidth,
            MaximumWindowSize, storageError)
        || !file.readInteger("window", "height", candidate.windowHeight, MinimumWindowHeight,
            MaximumWindowSize, storageError)
        || !file.readInteger("settings", "soundVolume", candidate.settings.soundVolume, 0, 100,
            storageError)
        || !file.readFlag("settings", "vsync", candidate.settings.vsync, storageError)
        || !file.readFlag("settings", "screenShake", candidate.settings.screenShake, storageError)
        || !file.readText("settings", "language", candidate.settings.language, storageError)) {
        error = storageError.message;
        return false;
    }
    if (candidate.settings.language.empty()) {
        error = "Invalid profile value: settings.language.";
        return false;
    }
    if (!validLanguage(candidate.settings.language)) {
        // Язык из чужой версии не делает профиль повреждённым: используем запасной.
        candidate.settings.language = "en";
    }

    if (!file.readInteger("progress", "unlockedLevel", candidate.progress.unlockedLevel, 1,
            LevelCount, storageError)
        || !file.readFlag("progress", "completedAll", candidate.progress.completedAll, storageError)) {
        error = storageError.message;
        return false;
    }
    for (int level = 1; level <= LevelCount; ++level) {
        if (!file.readInteger("progress", scoreKey(level),
                candidate.progress.bestScores[static_cast<std::size_t>(level - 1)], 0,
                std::numeric_limits<int>::max(), storageError)) {
            error = storageError.message;
            return false;
        }
    }
    profile = std::move(candidate);
    return true;
}

bool saveProfile(const std::filesystem::path& path, const Profile& profile, std::string& error)
{
    error.clear();
    if (profile.windowWidth < MinimumWindowWidth || profile.windowWidth > MaximumWindowSize
        || profile.windowHeight < MinimumWindowHeight || profile.windowHeight > MaximumWindowSize
        || profile.settings.soundVolume < 0 || profile.settings.soundVolume > 100
        || !validLanguage(profile.settings.language)
        || profile.progress.unlockedLevel < 1 || profile.progress.unlockedLevel > LevelCount) {
        error = "The profile contains invalid values.";
        return false;
    }
    for (int score : profile.progress.bestScores) {
        if (score < 0) {
            error = "The profile contains a negative level score.";
            return false;
        }
    }

    NeuexpEngine::DataFile file;
    if (!file.setNumber("window", "width", profile.windowWidth)
        || !file.setNumber("window", "height", profile.windowHeight)
        || !file.setNumber("settings", "soundVolume", profile.settings.soundVolume)
        || !file.setFlag("settings", "vsync", profile.settings.vsync)
        || !file.setFlag("settings", "screenShake", profile.settings.screenShake)
        || !file.setText("settings", "language", profile.settings.language)
        || !file.setNumber("progress", "unlockedLevel", profile.progress.unlockedLevel)
        || !file.setFlag("progress", "completedAll", profile.progress.completedAll)) {
        error = "Cannot build the profile document.";
        return false;
    }
    for (int level = 1; level <= LevelCount; ++level) {
        if (!file.setNumber("progress", scoreKey(level),
                profile.progress.bestScores[static_cast<std::size_t>(level - 1)])) {
            error = "Cannot build the profile document.";
            return false;
        }
    }

    NeuexpEngine::StorageError storageError;
    if (!file.save(path, storageError)) {
        error = storageError.message;
        return false;
    }
    return true;
}
}
