#include "audio.h"

#include <array>
#include <cstddef>
#include <cstdio>
#include <string>

namespace Nehopio
{
namespace
{
constexpr std::array<const char*, SoundCount> SoundFiles{
    "nehopio/sounds/jump.wav",
    "nehopio/sounds/coin.wav",
    "nehopio/sounds/stomp.wav",
    "nehopio/sounds/break.wav",
    "nehopio/sounds/bump.wav",
    "nehopio/sounds/powerup.wav",
    "nehopio/sounds/win.wav",
    "nehopio/sounds/death.wav",
};
constexpr float EffectVolume = 0.45F;

static_assert(SoundFiles[SoundCount - 1] != nullptr, "The sound file list is shorter than the Sound enumeration.");
}

bool Audio::load(const NeuexpEngine::ResourceFiles& files, NeuexpEngine::ResourceError& error)
{
    for (std::size_t index = 0; index < SoundCount; ++index) {
        if (!resources[index].load(files, SoundFiles[index], error)) {
            return false;
        }
    }
    if (!system.start(error)) {
        // Отсутствие устройства не должно мешать запуску демо.
        std::fprintf(stderr, "Nehopio: %s Continuing without sound.\n", error.message.c_str());
    }
    return true;
}

void Audio::play(Sound sound)
{
    if (!system.available()) {
        return;
    }
    const std::size_t index = static_cast<std::size_t>(sound);
    // Новый экземпляр заменяет прежний: звук начинается сначала.
    instances[index] = NeuexpEngine::SoundInstance();
    NeuexpEngine::ResourceError error;
    if (!system.createInstance(resources[index], instances[index], error)) {
        std::fprintf(stderr, "Nehopio: cannot play a sound: %s\n", error.message.c_str());
        return;
    }
    instances[index].setVolume(EffectVolume);
    instances[index].play();
}

void Audio::shutdown()
{
    system.shutdown();
}
}
