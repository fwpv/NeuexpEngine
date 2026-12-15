#pragma once

#include "types.h"

#include <array>
#include <filesystem>
#include <string>

namespace Vitrage
{
constexpr char ProfileFileName[] = "vitrage.neuexp";

constexpr int DefaultWindowWidth = 1280;
constexpr int DefaultWindowHeight = 720;
// 90% опорной рамки: при меньшем масштабе подписи HUD перестают помещаться
// в отведённые места и накладываются на соседние строки.
constexpr int MinimumWindowWidth = 1152;
constexpr int MinimumWindowHeight = 648;

constexpr int VolumeStep = 10;

struct Settings
{
    int soundVolume = 80;
    bool vsync = false;
    bool screenShake = true;
    bool textureFiltering = false;
    std::string language = "ru";
};

struct Progress
{
    int unlockedLevel = 1;
    bool completedAll = false;
    std::array<int, LevelCount> bestScores{};
};

// Размер и положение окна в профиль не входят: окно открывается с размерами по умолчанию.
struct Profile
{
    Settings settings;
    Progress progress;
};

// Отсутствующий файл даёт значения по умолчанию. Повреждённый файл не меняет
// profile. Числа вне допустимых границ приводятся к ним, как и в GUI-демо.
bool loadProfile(const std::filesystem::path& path, Profile& profile, std::string& error);
// Создаёт каталоги и безопасно заменяет файл. Ошибки записи не скрываются.
bool saveProfile(const std::filesystem::path& path, const Profile& profile, std::string& error);
}
