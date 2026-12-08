#pragma once

#include "app/input.h"

#include <filesystem>
#include <string>

namespace GuiDemo
{
namespace NE = NeuexpEngine;

constexpr char ProfileFileName[] = "profile.neuexp";

constexpr int DefaultWindowWidth = 900;
constexpr int DefaultWindowHeight = 800;
constexpr int MinimumWindowWidth = 480;
constexpr int MinimumWindowHeight = 360;

constexpr float MinScale = 0.75F;
constexpr float MaxScale = 2.0F;
constexpr float MinSpinSpeed = 0.25F;
constexpr float MaxSpinSpeed = 4.0F;

struct WindowSize
{
    int width = DefaultWindowWidth;
    int height = DefaultWindowHeight;
};

struct Settings
{
    float scale = 1;
    bool vsync = false;
    bool images = false;
    bool bitmapText = false;
    bool textFiltering = false;
    std::string language = "ru";
    float spinSpeed = 1;
};

struct Controls
{
    NE::Key resetFlight = NE::Key::R;
    NE::Key orbit = NE::Key::O;
};

struct Profile
{
    WindowSize window;
    Settings settings;
    Controls controls;
    double bestFlightTime = 0;
};

// Отсутствующий файл даёт значения по умолчанию. Повреждённый файл не меняет
// profile. Значения вне текущих ограничений интерфейса приводятся к ним. После
// ошибки файл нельзя перезаписывать без явного применения настроек.
bool loadProfile(const std::filesystem::path& path, Profile& profile, std::string& error);
// Создаёт каталоги и безопасно заменяет файл.
bool saveProfile(const std::filesystem::path& path, const Profile& profile, std::string& error);
}
