#include "audio.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>

namespace Vitrage
{
namespace
{
constexpr std::array<const char*, SoundCount> SoundFiles{
    "vitrage/sounds/paddle.wav",
    "vitrage/sounds/block_hit.wav",
    "vitrage/sounds/block_break.wav",
    "vitrage/sounds/explode.wav",
    "vitrage/sounds/laser.wav",
    "vitrage/sounds/drop.wav",
    "vitrage/sounds/powerup.wav",
    "vitrage/sounds/ball_lost.wav",
    "vitrage/sounds/shield.wav",
    "vitrage/sounds/level_clear.wav",
    "vitrage/sounds/level_fail.wav",
    "vitrage/sounds/victory.wav",
    "vitrage/sounds/ui_click.wav",
};
}

bool Audio::load(const NeuexpEngine::ResourceFiles& files, NeuexpEngine::ResourceError& error)
{
    for (std::size_t index = 0; index < resources.size(); ++index) {
        if (!resources[index].load(files, SoundFiles[index], error)) {
            return false;
        }
    }
    if (!system.start(error)) {
        std::fprintf(stderr, "Vitrage: %s Continuing without sound.\n", error.message.c_str());
    }
    system.setMasterVolume(volume);
    return true;
}

void Audio::setVolume(int percent)
{
    volume = static_cast<float>(std::clamp(percent, 0, 100)) / 100.0F;
    system.setMasterVolume(volume);
}

void Audio::play(SoundId sound)
{
    if (!system.available()) {
        return;
    }
    NeuexpEngine::ResourceError error;
    if (!system.play(resources[static_cast<std::size_t>(sound)], error)) {
        std::fprintf(stderr, "Vitrage: cannot play a sound: %s\n", error.message.c_str());
    }
}

void Audio::update()
{
    system.update();
}

void Audio::shutdown()
{
    system.shutdown();
}
}
