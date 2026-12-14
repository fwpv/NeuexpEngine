#pragma once

#include "types.h"

#include <array>
#include <filesystem>
#include <string>

namespace Vitrage
{
constexpr char ApplicationDirectory[] = "vitrage";
constexpr char ProfileFileName[] = "profile.neuexp";

constexpr int DefaultWindowWidth = 1280;
constexpr int DefaultWindowHeight = 720;
constexpr int MinimumWindowWidth = 960;
constexpr int MinimumWindowHeight = 600;

constexpr int VolumeStep = 10;

struct Settings
{
    int soundVolume = 80;
    bool vsync = false;
    bool screenShake = true;
    std::string language = "ru";
};

struct Progress
{
    int unlockedLevel = 1;
    bool completedAll = false;
    std::array<int, LevelCount> bestScores{};
};

struct Profile
{
    int windowWidth = DefaultWindowWidth;
    int windowHeight = DefaultWindowHeight;
    Settings settings;
    Progress progress;
};

// Отсутствующий файл даёт значения по умолчанию. Повреждённый файл не меняет
// profile. Числа вне допустимых границ приводятся к ним, как и в GUI-демо.
bool loadProfile(const std::filesystem::path& path, Profile& profile, std::string& error);
// Создаёт каталоги и безопасно заменяет файл. Ошибки записи не скрываются.
bool saveProfile(const std::filesystem::path& path, const Profile& profile, std::string& error);
}
