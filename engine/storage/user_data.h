#pragma once

#include "storage_error.h"

#include <filesystem>
#include <string_view>

namespace NeuexpEngine
{
// Абсолютный каталог пользовательских данных приложения:
// Windows — %APPDATA%/<application>, Linux — $XDG_DATA_HOME/<application>
// или $HOME/.local/share/<application>, если XDG_DATA_HOME не задан
// или задан относительным путём.
// application — один компонент пути из ASCII-букв, цифр, '_' и '-'.
// Каталог не создаётся. При ошибке result не меняется.
bool userDataDirectory(std::string_view application, std::filesystem::path& result,
    StorageError& error);
}
