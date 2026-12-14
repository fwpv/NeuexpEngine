#include "profile.h"

#include "storage/data_file.h"

#include <cmath>
#include <limits>
#include <string>
#include <utility>

namespace GuiDemo
{
constexpr int MaximumWindowSize = 65535;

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
    if (!file.readInteger("window", "width", candidate.window.width, MinimumWindowWidth,
            MaximumWindowSize, storageError)
        || !file.readInteger("window", "height", candidate.window.height, MinimumWindowHeight,
            MaximumWindowSize, storageError)) {
        error = storageError.message;
        return false;
    }

    double scale = candidate.settings.scale;
    double spinSpeed = candidate.settings.spinSpeed;
    if (!file.readNumber("settings", "scale", scale, MinScale, MaxScale, storageError)
        || !file.readFlag("settings", "vsync", candidate.settings.vsync, storageError)
        || !file.readFlag("settings", "images", candidate.settings.images, storageError)
        || !file.readFlag("settings", "bitmapText", candidate.settings.bitmapText, storageError)
        || !file.readFlag("settings", "textFiltering", candidate.settings.textFiltering, storageError)
        || !file.readText("settings", "language", candidate.settings.language, storageError)
        || !file.readNumber("settings", "spinSpeed", spinSpeed, MinSpinSpeed, MaxSpinSpeed,
            storageError)) {
        error = storageError.message;
        return false;
    }
    if (candidate.settings.language.empty()) {
        error = "Invalid profile value: settings.language.";
        return false;
    }
    candidate.settings.scale = static_cast<float>(scale);
    candidate.settings.spinSpeed = static_cast<float>(spinSpeed);

    std::string resetName = NE::keyName(candidate.controls.resetFlight);
    std::string orbitName = NE::keyName(candidate.controls.orbit);
    if (!file.readText("controls", "resetFlight", resetName, storageError)
        || !file.readText("controls", "orbit", orbitName, storageError)) {
        error = storageError.message;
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

    if (!file.readNumber("records", "bestFlightTime", candidate.bestFlightTime, 0,
            std::numeric_limits<double>::max(), storageError)) {
        error = storageError.message;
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
