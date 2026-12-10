#include "audio.h"

#include <array>
#include <cstddef>
#include <cstdio>
#include <string>

namespace PlumeSiege
{
namespace
{
constexpr std::array<const char*, SoundCount> SoundFiles{
    "plume_siege/sounds/stretch.wav",
    "plume_siege/sounds/launch.wav",
    "plume_siege/sounds/ability_dash.wav",
    "plume_siege/sounds/ability_slam.wav",
    "plume_siege/sounds/hit_wood.wav",
    "plume_siege/sounds/hit_ice.wav",
    "plume_siege/sounds/hit_stone.wav",
    "plume_siege/sounds/blast.wav",
    "plume_siege/sounds/target_down.wav",
    "plume_siege/sounds/victory.wav",
    "plume_siege/sounds/defeat.wav",
};
constexpr float EffectVolume = 0.5F;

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
        std::fprintf(stderr, "PlumeSiege: %s Continuing without sound.\n", error.message.c_str());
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
        std::fprintf(stderr, "PlumeSiege: cannot play a sound: %s\n", error.message.c_str());
        return;
    }
    instances[index].setVolume(EffectVolume);
    instances[index].play();
}

void Audio::setEnabled(bool enabled)
{
    system.setMasterVolume(enabled ? 1.0F : 0.0F);
}

void Audio::shutdown()
{
    system.shutdown();
}
}
