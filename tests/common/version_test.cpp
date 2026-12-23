#include "core/version.h"

#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
using namespace NeuexpEngine;

// Собственный файл версии игры: такое же значение, как у движка.
inline const Version GameVersion{2, 4, 1, "build_17"};

Version versionWithLocalSuffix()
{
    return Version{3, 1, 4, std::string("rc_1")};
}

void require(bool condition, const std::string& message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void checkEngineVersion()
{
    const Version& version = engineVersion();
    require(!version.suffix.empty(), "Engine version suffix is empty.");
    const std::string expected = std::to_string(version.major) + "." + std::to_string(version.minor)
        + "." + std::to_string(version.subversion) + "_" + version.suffix;
    require(version.toString() == expected, "Engine version text does not match its components.");
    require(engineVersion().major == version.major && engineVersion().minor == version.minor
        && engineVersion().subversion == version.subversion && engineVersion().suffix == version.suffix,
        "engineVersion() returns a different value on each call.");
}

void checkGameVersion()
{
    const Version& game = GameVersion;
    require(game.major == 2 && game.minor == 4 && game.subversion == 1 && game.suffix == "build_17",
        "Unexpected game version: " + game.toString());
    require(game.toString() == "2.4.1_build_17", "Game version text was formatted incorrectly.");
}

void checkSuffixOwnership()
{
    const Version version = versionWithLocalSuffix();
    require(version.suffix == "rc_1" && version.toString() == "3.1.4_rc_1",
        "Version does not own its suffix.");
}

void checkFormatting()
{
    require(Version{}.toString() == "0.0.0_development", "Default version has no suffix.");
    require(Version{0, 0, 0, "release"}.toString() == "0.0.0_release",
        "Release version was formatted incorrectly.");
    require(Version{12, 345, 67890, "development"}.toString() == "12.345.67890_development",
        "Development version was formatted incorrectly.");
    require(Version{1, 2, 3, "build_42-rc.1_extra"}.toString() == "1.2.3_build_42-rc.1_extra",
        "Custom version was formatted incorrectly.");
}
}

int main()
{
    try {
        checkEngineVersion();
        checkGameVersion();
        checkSuffixOwnership();
        checkFormatting();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
