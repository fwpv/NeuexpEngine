#include "profile.h"

#include "storage/data_file.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace Vitrage
{
namespace
{
constexpr int MaximumWindowSize = 65535;

std::string valueName(std::string_view section, std::string_view key)
{
    return std::string(section) + "." + std::string(key);
}

bool readInteger(const NeuexpEngine::DataFile& file, std::string_view section, std::string_view key,
    int minimum, int maximum, int& value, std::string& error)
{
    double number = static_cast<double>(value);
    const NeuexpEngine::ValueStatus status = file.readNumber(section, key, number);
    if (status == NeuexpEngine::ValueStatus::Missing) {
        return true;
    }
    if (status == NeuexpEngine::ValueStatus::WrongType || !std::isfinite(number)
        || std::floor(number) != number) {
        error = "Invalid profile value: " + valueName(section, key) + ".";
        return false;
    }
    value = static_cast<int>(std::clamp(number, static_cast<double>(minimum),
        static_cast<double>(maximum)));
    return true;
}

bool readFlag(const NeuexpEngine::DataFile& file, std::string_view section, std::string_view key,
    bool& value, std::string& error)
{
    const NeuexpEngine::ValueStatus status = file.readFlag(section, key, value);
    if (status == NeuexpEngine::ValueStatus::Missing) {
        return true;
    }
    if (status == NeuexpEngine::ValueStatus::WrongType) {
        error = "Invalid profile value: " + valueName(section, key) + ".";
        return false;
    }
    return true;
}

bool readText(const NeuexpEngine::DataFile& file, std::string_view section, std::string_view key,
    std::string& value, std::string& error)
{
    std::string text = value;
    const NeuexpEngine::ValueStatus status = file.readText(section, key, text);
    if (status == NeuexpEngine::ValueStatus::Missing) {
        return true;
    }
    if (status == NeuexpEngine::ValueStatus::WrongType || text.empty()) {
        error = "Invalid profile value: " + valueName(section, key) + ".";
        return false;
    }
    value = std::move(text);
    return true;
}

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
    if (!readInteger(file, "window", "width", MinimumWindowWidth, MaximumWindowSize,
            candidate.windowWidth, error)
        || !readInteger(file, "window", "height", MinimumWindowHeight, MaximumWindowSize,
            candidate.windowHeight, error)
        || !readInteger(file, "settings", "soundVolume", 0, 100,
            candidate.settings.soundVolume, error)
        || !readFlag(file, "settings", "vsync", candidate.settings.vsync, error)
        || !readFlag(file, "settings", "screenShake", candidate.settings.screenShake, error)
        || !readText(file, "settings", "language", candidate.settings.language, error)) {
        return false;
    }
    if (!validLanguage(candidate.settings.language)) {
        // Язык из чужой версии не делает профиль повреждённым: используем запасной.
        candidate.settings.language = "en";
    }

    if (!readInteger(file, "progress", "unlockedLevel", 1, LevelCount,
            candidate.progress.unlockedLevel, error)
        || !readFlag(file, "progress", "completedAll", candidate.progress.completedAll, error)) {
        return false;
    }
    for (int level = 1; level <= LevelCount; ++level) {
        if (!readInteger(file, "progress", scoreKey(level), 0, std::numeric_limits<int>::max(),
                candidate.progress.bestScores[static_cast<std::size_t>(level - 1)], error)) {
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
