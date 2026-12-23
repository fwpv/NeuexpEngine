#pragma once

#include <cstdint>
#include <string>

namespace NeuexpEngine
{
// Version — представляет версию движка,
// а также, при необходимости, игры, которая использует движок.
// Формат версии: major.minor.subversion_suffix — три неотрицательных целых числа
// и непустой суффикс.
// Суффикс может принимать одно из следующих значений:
// development — незавершённая разработка;
// release — окончательная версия, которая фиксируется тегом git;
// любая другая строка по желанию пользователя.
struct Version
{
    std::uint64_t major = 0;
    std::uint64_t minor = 0;
    std::uint64_t subversion = 0;
    std::string suffix = "development";

    // Запись major.minor.subversion_suffix.
    std::string toString() const;
};

// Файл версии движка: текущая версия движка.
inline const Version& engineVersion()
{
    static const Version version{1, 0, 0, "development"};
    return version;
}
}
