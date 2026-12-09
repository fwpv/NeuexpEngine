#include "profile.h"

#include "storage/data_file.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace GuiDemo
{
namespace
{
constexpr int MaximumWindowSize = 65535;

std::string valueName(std::string_view section, std::string_view key)
{
    return std::string(section) + "." + std::string(key);
}

bool readInteger(const NE::DataFile& file, std::string_view section, std::string_view key,
    int minimum, int maximum, int& value, std::string& error)
{
    double number = static_cast<double>(value);
    const NE::ValueStatus status = file.readNumber(section, key, number);
    if (status == NE::ValueStatus::Missing) {
        return true;
    }
    if (status == NE::ValueStatus::WrongType || !std::isfinite(number)
        || std::floor(number) != number) {
        error = "Invalid profile value: " + valueName(section, key) + ".";
        return false;
    }
    // Границы — текущие допустимые значения интерфейса, а не формат файла:
    // смена ограничений не должна делать сохранённый профиль негодным.
    value = static_cast<int>(std::clamp(number, static_cast<double>(minimum),
        static_cast<double>(maximum)));
    return true;
}

bool readNumber(const NE::DataFile& file, std::string_view section, std::string_view key,
    double minimum, double maximum, double& value, std::string& error)
{
    double number = value;
    const NE::ValueStatus status = file.readNumber(section, key, number);
    if (status == NE::ValueStatus::Missing) {
        return true;
    }
    if (status == NE::ValueStatus::WrongType || !std::isfinite(number)) {
        error = "Invalid profile value: " + valueName(section, key) + ".";
        return false;
    }
    value = std::clamp(number, minimum, maximum);
    return true;
}

bool readFlag(const NE::DataFile& file, std::string_view section, std::string_view key,
    bool& value, std::string& error)
{
    const NE::ValueStatus status = file.readFlag(section, key, value);
    if (status == NE::ValueStatus::Missing) {
        return true;
    }
    if (status == NE::ValueStatus::WrongType) {
        error = "Invalid profile value: " + valueName(section, key) + ".";
        return false;
    }
    return true;
}

bool readText(const NE::DataFile& file, std::string_view section, std::string_view key,
    std::string& value, std::string& error)
{
    std::string text = value;
    const NE::ValueStatus status = file.readText(section, key, text);
    if (status == NE::ValueStatus::Missing) {
        return true;
    }
    if (status == NE::ValueStatus::WrongType || text.empty()) {
        error = "Invalid profile value: " + valueName(section, key) + ".";
        return false;
    }
    value = std::move(text);
    return true;
}
}

bool loadProfile(const std::filesystem::path& path, Profile& profile, std::string& error)
{
    error.clear();
    NE::DataFile file;
    NE::StorageError storageError;
    if (!file.load(path, storageError)) {
        error = storageError.message;
        return false;
    }

    Profile candidate;
    if (!readInteger(file, "window", "width", MinimumWindowWidth, MaximumWindowSize,
            candidate.window.width, error)
        || !readInteger(file, "window", "height", MinimumWindowHeight, MaximumWindowSize,
            candidate.window.height, error)) {
        return false;
    }

    double scale = candidate.settings.scale;
    double spinSpeed = candidate.settings.spinSpeed;
    if (!readNumber(file, "settings", "scale", MinScale, MaxScale, scale, error)
        || !readFlag(file, "settings", "vsync", candidate.settings.vsync, error)
        || !readFlag(file, "settings", "images", candidate.settings.images, error)
        || !readFlag(file, "settings", "bitmapText", candidate.settings.bitmapText, error)
        || !readFlag(file, "settings", "textFiltering", candidate.settings.textFiltering, error)
        || !readText(file, "settings", "language", candidate.settings.language, error)
        || !readNumber(file, "settings", "spinSpeed", MinSpinSpeed, MaxSpinSpeed,
            spinSpeed, error)) {
        return false;
    }
    candidate.settings.scale = static_cast<float>(scale);
    candidate.settings.spinSpeed = static_cast<float>(spinSpeed);

    std::string resetName = NE::keyName(candidate.controls.resetFlight);
    std::string orbitName = NE::keyName(candidate.controls.orbit);
    if (!readText(file, "controls", "resetFlight", resetName, error)
        || !readText(file, "controls", "orbit", orbitName, error)) {
        return false;
    }
    if (!NE::keyFromName(resetName, candidate.controls.resetFlight)
        || !NE::keyFromName(orbitName, candidate.controls.orbit)) {
        error = "Invalid key name in the profile controls.";
        return false;
    }
    if (candidate.controls.resetFlight == NE::Key::Escape
        || candidate.controls.orbit == NE::Key::Escape) {
        error = "Escape is reserved for the menu and cannot be used as a game control.";
        return false;
    }
    if (candidate.controls.resetFlight == candidate.controls.orbit) {
        error = "The profile controls use the same key.";
        return false;
    }

    if (!readNumber(file, "records", "bestFlightTime", 0,
            std::numeric_limits<double>::max(), candidate.bestFlightTime, error)) {
        return false;
    }

    profile = std::move(candidate);
    return true;
}

bool saveProfile(const std::filesystem::path& path, const Profile& profile, std::string& error)
{
    error.clear();
    const bool validWindow = profile.window.width >= MinimumWindowWidth
        && profile.window.width <= MaximumWindowSize
        && profile.window.height >= MinimumWindowHeight
        && profile.window.height <= MaximumWindowSize;
    const bool validSettings = std::isfinite(profile.settings.scale)
        && profile.settings.scale >= MinScale && profile.settings.scale <= MaxScale
        && std::isfinite(profile.settings.spinSpeed)
        && profile.settings.spinSpeed >= MinSpinSpeed && profile.settings.spinSpeed <= MaxSpinSpeed
        && !profile.settings.language.empty();
    const bool validControls = profile.controls.resetFlight != NE::Key::Unknown
        && profile.controls.orbit != NE::Key::Unknown
        && profile.controls.resetFlight != NE::Key::Escape
        && profile.controls.orbit != NE::Key::Escape
        && profile.controls.resetFlight != profile.controls.orbit;
    const bool validRecord = std::isfinite(profile.bestFlightTime) && profile.bestFlightTime >= 0;
    if (!validWindow || !validSettings || !validControls || !validRecord) {
        error = "The profile contains invalid values.";
        return false;
    }

    NE::DataFile file;
    if (!file.setNumber("window", "width", profile.window.width)
        || !file.setNumber("window", "height", profile.window.height)
        || !file.setNumber("settings", "scale", profile.settings.scale)
        || !file.setFlag("settings", "vsync", profile.settings.vsync)
        || !file.setFlag("settings", "images", profile.settings.images)
        || !file.setFlag("settings", "bitmapText", profile.settings.bitmapText)
        || !file.setFlag("settings", "textFiltering", profile.settings.textFiltering)
        || !file.setText("settings", "language", profile.settings.language)
        || !file.setNumber("settings", "spinSpeed", profile.settings.spinSpeed)
        || !file.setText("controls", "resetFlight", NE::keyName(profile.controls.resetFlight))
        || !file.setText("controls", "orbit", NE::keyName(profile.controls.orbit))
        || !file.setNumber("records", "bestFlightTime", profile.bestFlightTime)) {
        error = "Cannot build the profile document.";
        return false;
    }

    NE::StorageError storageError;
    if (!file.save(path, storageError)) {
        error = storageError.message;
        return false;
    }
    return true;
}
}
