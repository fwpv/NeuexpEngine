#pragma once

#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>

namespace TestSupport
{
// Уникальный пустой каталог в рабочем каталоге сборки: тесты не зависят
// от общего временного каталога и убирают за собой.
class TempDirectory
{
public:
    explicit TempDirectory(const std::string& prefix)
    {
        std::error_code code;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        directory = std::filesystem::current_path() / (prefix + std::to_string(stamp));
        std::filesystem::remove_all(directory, code);
        std::filesystem::create_directories(directory, code);
        if (code) {
            throw std::runtime_error("Cannot create the temporary directory: " + code.message());
        }
    }

    ~TempDirectory()
    {
        std::error_code code;
        std::filesystem::remove_all(directory, code);
    }

    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;

    const std::filesystem::path& path() const
    {
        return directory;
    }

private:
    std::filesystem::path directory;
};
}
