#pragma once

#include <cstddef>

namespace Nehopio
{
// Короткие звуковые эффекты демо. Порядок совпадает с набором файлов в Audio.
enum class Sound
{
    Jump,
    Coin,
    Stomp,
    Break,
    Bump,
    PowerUp,
    Win,
    Death
};

inline constexpr std::size_t SoundCount = static_cast<std::size_t>(Sound::Death) + 1;
}
