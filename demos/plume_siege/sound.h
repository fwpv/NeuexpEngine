#pragma once

#include <cstddef>

namespace PlumeSiege
{
// Звуковые эффекты демо. Порядок совпадает с набором файлов в Audio.
enum class Sound
{
    Stretch,
    Launch,
    AbilityDash,
    AbilitySlam,
    HitWood,
    HitIce,
    HitStone,
    Blast,
    TargetDown,
    Victory,
    Defeat
};

inline constexpr std::size_t SoundCount = static_cast<std::size_t>(Sound::Defeat) + 1;
}
