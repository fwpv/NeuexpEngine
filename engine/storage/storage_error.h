#pragma once

#include <string>

namespace NeuexpEngine
{
enum class StorageErrorCode
{
    None,
    InvalidPath,
    Io
};

struct StorageError
{
    StorageErrorCode code = StorageErrorCode::None;
    std::string message;
};
}
