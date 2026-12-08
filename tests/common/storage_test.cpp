#include "storage/user_data.h"

#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

#ifndef _WIN32
#include <cstdlib>
#endif

namespace
{
using namespace NeuexpEngine;

void require(bool condition, const std::string& message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

void expectInvalid(const std::string& application)
{
    StorageError error;
    std::filesystem::path result = "unchanged";
    const bool success = userDataDirectory(application, result, error);
    require(!success, "Invalid application name accepted: " + application);
    require(error.code == StorageErrorCode::InvalidPath, "Wrong error code for: " + application);
    require(!error.message.empty(), "Empty error message for: " + application);
    require(result == std::filesystem::path("unchanged"), "Result changed on error.");
}

void checkDefaultDirectory()
{
    StorageError error;
    std::filesystem::path result;
    require(userDataDirectory("neuexp_storage_test", result, error), error.message);
    require(result.is_absolute(), "User data directory is not absolute.");
    require(result.filename() == std::filesystem::path("neuexp_storage_test"),
        "Application name is not the last path component.");

    std::filesystem::path repeated;
    require(userDataDirectory("neuexp_storage_test", repeated, error), error.message);
    require(result == repeated, "The user data directory depends on the call.");
}

#ifndef _WIN32
// Восстанавливает переменную окружения, чтобы тесты не влияли друг на друга
// и на окружение процесса.
class EnvironmentGuard
{
public:
    EnvironmentGuard(const char* name, std::optional<std::string> value)
        : name_(name)
    {
        if (const char* previous = std::getenv(name))
        {
            previous_ = previous;
        }
        apply(value);
    }

    ~EnvironmentGuard()
    {
        apply(previous_);
    }

    EnvironmentGuard(const EnvironmentGuard&) = delete;
    EnvironmentGuard& operator=(const EnvironmentGuard&) = delete;

private:
    void apply(const std::optional<std::string>& value) const
    {
        if (value)
        {
            (void)setenv(name_.c_str(), value->c_str(), 1);
        }
        else
        {
            (void)unsetenv(name_.c_str());
        }
    }

    std::string name_;
    std::optional<std::string> previous_;
};

void checkLinuxEnvironment()
{
    const std::filesystem::path temporary =
        std::filesystem::temp_directory_path() / "neuexp_storage_environment";
    std::error_code code;
    std::filesystem::remove_all(temporary, code);
    std::filesystem::create_directories(temporary, code);

    {
        EnvironmentGuard xdg("XDG_DATA_HOME", temporary.u8string());
        EnvironmentGuard home("HOME", std::string("/unused-home"));
        StorageError error;
        std::filesystem::path result;
        require(userDataDirectory("app", result, error), error.message);
        require(result == temporary / "app", "XDG_DATA_HOME was not used.");
    }
    {
        EnvironmentGuard xdg("XDG_DATA_HOME", std::nullopt);
        EnvironmentGuard home("HOME", temporary.u8string());
        StorageError error;
        std::filesystem::path result;
        require(userDataDirectory("app", result, error), error.message);
        require(result == temporary / ".local" / "share" / "app",
            "HOME fallback was not used.");
    }
    {
        EnvironmentGuard xdg("XDG_DATA_HOME", std::string("relative/path"));
        EnvironmentGuard home("HOME", temporary.u8string());
        StorageError error;
        std::filesystem::path result;
        require(userDataDirectory("app", result, error), error.message);
        require(result == temporary / ".local" / "share" / "app",
            "A relative XDG_DATA_HOME was not ignored.");
    }

    std::filesystem::remove_all(temporary, code);
}
#endif
}

int main()
{
    try
    {
        checkDefaultDirectory();
        for (const std::string& name : { std::string(), std::string("."), std::string(".."),
            std::string("a/b"), std::string("a\\b"), std::string("a b"), std::string("a.b"),
            std::string("a\0b", 3), std::string(u8"приложение") })
        {
            expectInvalid(name);
        }
#ifndef _WIN32
        checkLinuxEnvironment();
#endif
        return 0;
    } catch (const std::exception& exception)
    {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
