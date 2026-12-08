#pragma once

#include <string>

namespace NeuexpEngine
{
enum class StorageErrorCode
{
    None,
    InvalidPath,
    Io,
    InvalidFormat,
    UnsupportedVersion
};

struct StorageError
{
    StorageErrorCode code = StorageErrorCode::None;
    std::string message;
};

// Ошибка формата текстового файла с номером строки.
inline StorageError invalidFormatError(int line, const std::string& message)
{
    return {StorageErrorCode::InvalidFormat,
        "Line " + std::to_string(line) + ": " + message};
}
}
