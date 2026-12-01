#include "audio.h"

#include <miniaudio.h>

#include <array>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <string>

namespace PlumeSiege
{
struct Audio::Impl
{
    ma_engine engine{};
    std::array<ma_sound, 11> sounds{};
    std::size_t initialized = 0;
    bool engineReady = false;
    bool enabled = true;
};

namespace
{
constexpr std::array<const char*, 11> SoundFiles{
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
}

Audio::Audio()
    : impl(std::make_unique<Impl>())
{
}

Audio::~Audio()
{
    shutdown();
}

bool Audio::load(const NeuexpEngine::ResourceFiles& files, NeuexpEngine::ResourceError& error)
{
    shutdown();
    if (ma_engine_init(nullptr, &impl->engine) != MA_SUCCESS) {
        std::fprintf(stderr, "PlumeSiege: audio device is unavailable, continuing without sound.\n");
        return true;
    }
    impl->engineReady = true;
    for (std::size_t index = 0; index < SoundFiles.size(); ++index) {
        std::filesystem::path path;
        if (!files.resolve(SoundFiles[index], path, error)) {
            shutdown();
            return false;
        }
        const std::string name = path.u8string();
        if (ma_sound_init_from_file(&impl->engine, name.c_str(), MA_SOUND_FLAG_DECODE, nullptr, nullptr,
                &impl->sounds[index]) != MA_SUCCESS) {
            error = {NeuexpEngine::ResourceErrorCode::Io, std::string("Cannot load sound: ") + SoundFiles[index]};
            shutdown();
            return false;
        }
        ma_sound_set_volume(&impl->sounds[index], EffectVolume);
        ++impl->initialized;
    }
    return true;
}

void Audio::play(Sound sound)
{
    if (!impl->engineReady || !impl->enabled) {
        return;
    }
    const std::size_t index = static_cast<std::size_t>(sound);
    if (index >= impl->initialized) {
        return;
    }
    ma_sound_seek_to_pcm_frame(&impl->sounds[index], 0);
    ma_sound_start(&impl->sounds[index]);
}

void Audio::setEnabled(bool enabled)
{
    impl->enabled = enabled;
}

bool Audio::isEnabled() const
{
    return impl->enabled;
}

void Audio::shutdown()
{
    if (!impl) {
        return;
    }
    if (impl->engineReady) {
        for (std::size_t index = 0; index < impl->initialized; ++index) {
            ma_sound_uninit(&impl->sounds[index]);
        }
        impl->initialized = 0;
        ma_engine_uninit(&impl->engine);
        impl->engineReady = false;
    }
}
}
