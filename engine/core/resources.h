#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace NeuexpEngine
{
enum class ResourceErrorCode
{
    None,
    InvalidPath,
    Io,
    InvalidImage,
    InvalidSound,
    // Содержимое файла данных, например уровня игры, не соответствует формату.
    InvalidData,
    LimitExceeded,
    InvalidState,
    Graphics,
    InvalidLayoutOptions
};

struct ResourceError
{
    ResourceErrorCode code = ResourceErrorCode::None;
    std::string message;
};

struct ResourceLimits
{
    std::size_t fileBytes = 64 * 1024 * 1024;
    std::size_t imageBytes = 64 * 1024 * 1024;
    std::size_t decoderBytes = 128 * 1024 * 1024;
    int imageDimension = 8192;
};

struct Image;

// Абсолютный каталог исполняемого файла, независимо от cwd и расположения ассетов.
// При ошибке result не меняется.
bool executableDirectory(std::filesystem::path& result, ResourceError& error);

class ResourceFiles
{
public:
    // Пустой root выбирает assets рядом с исполняемым файлом. Явный root должен
    // быть абсолютным. После инициализации изменение рабочей директории не влияет на пути.
    bool initialize(ResourceError& error, const std::filesystem::path& root = {});
    const std::filesystem::path& root() const;
    // Имена относительные, в UTF-8; выход за пределы root отклоняется.
    bool resolve(const std::string& name, std::filesystem::path& result, ResourceError& error) const;
    bool readBinary(const std::string& name, std::vector<std::uint8_t>& result,
        ResourceError& error, std::size_t maxBytes = ResourceLimits{}.fileBytes) const;
    // Читает байты без изменения переводов строк и без преобразования кодировки.
    bool readText(const std::string& name, std::string& result,
        ResourceError& error, std::size_t maxBytes = ResourceLimits{}.fileBytes) const;
    bool loadPng(const std::string& name, Image& result,
        ResourceError& error, const ResourceLimits& limits = {}) const;

private:
    std::filesystem::path directory;
};
}
