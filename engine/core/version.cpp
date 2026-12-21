#include "version.h"

#include <string>

namespace NeuexpEngine
{
std::string Version::toString() const
{
    std::string text = std::to_string(major) + "." + std::to_string(minor) + "."
        + std::to_string(subversion) + "_";
    text += suffix;
    return text;
}
}
