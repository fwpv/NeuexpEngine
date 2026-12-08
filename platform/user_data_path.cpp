#include "storage/user_data.h"

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <objbase.h>
#else
#include <cstdlib>
#endif

#include <filesystem>
#include <string>
#include <string_view>

namespace NeuexpEngine
{
namespace
{
bool validApplicationName(std::string_view application)
{
    if (application.empty())
    {
        return false;
    }
    for (const char symbol : application)
    {
        const bool letter = (symbol >= 'A' && symbol <= 'Z')
            || (symbol >= 'a' && symbol <= 'z');
        const bool digit = symbol >= '0' && symbol <= '9';
        if (!letter && !digit && symbol != '_' && symbol != '-')
        {
            return false;
        }
    }
    return true;
}

#ifdef _WIN32
bool roamingApplicationData(std::filesystem::path& result, StorageError& error)
{
    PWSTR text = nullptr;
    const HRESULT status = SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &text);
    if (FAILED(status) || text == nullptr)
    {
        if (text != nullptr)
        {
            CoTaskMemFree(text);
        }
        std::string message = "Cannot locate the roaming application data directory (HRESULT ";
        message += std::to_string(static_cast<long>(status));
        message += ").";
        error = {StorageErrorCode::Io, message};
        return false;
    }
    result = std::filesystem::path(text);
    CoTaskMemFree(text);
    return true;
}
#else
bool environmentValue(const char* name, std::string& result)
{
    const char* value = std::getenv(name);
    if (value == nullptr || *value == '\0')
    {
        return false;
    }
    result = value;
    return true;
}
#endif
}

bool userDataDirectory(std::string_view application, std::filesystem::path& result,
    StorageError& error)
{
    if (!validApplicationName(application))
    {
        error = {StorageErrorCode::InvalidPath,
            "The application name must contain only ASCII letters, digits, '_' and '-'."};
        return false;
    }

    std::filesystem::path directory;
#ifdef _WIN32
    if (!roamingApplicationData(directory, error))
    {
        return false;
    }
#else
    std::string base;
    const bool xdgUsable = environmentValue("XDG_DATA_HOME", base)
        && std::filesystem::path(base).is_absolute();
    if (!xdgUsable)
    {
        std::string home;
        if (!environmentValue("HOME", home))
        {
            error = {StorageErrorCode::Io,
                "Cannot determine the user data directory: XDG_DATA_HOME and HOME are unset."};
            return false;
        }
        base = home + "/.local/share";
    }
    directory = std::filesystem::path(base);
#endif

    if (!directory.is_absolute())
    {
        error = {StorageErrorCode::InvalidPath,
            "The user data base directory must be absolute."};
        return false;
    }

    result = directory / std::filesystem::u8path(std::string(application));
    error = {};
    return true;
}
}
