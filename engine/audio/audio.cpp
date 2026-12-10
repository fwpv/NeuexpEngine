#include "audio.h"

#include <miniaudio.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace NeuexpEngine
{
namespace
{
// Декодер освобождается на всех путях выхода, включая исключения выделения памяти.
struct DecoderGuard
{
    ma_decoder& decoder;

    ~DecoderGuard()
    {
        ma_decoder_uninit(&decoder);
    }
};
}

struct SoundResource::Data
{
    std::vector<float> frames;
    std::uint32_t sampleRate = 0;
    std::uint32_t channelCount = 0;
};

struct AudioSystem::Core
{
    ma_engine engine{};
    bool started = false;
};

struct SoundInstance::Impl
{
    std::shared_ptr<AudioSystem::Core> core;
    std::shared_ptr<const SoundResource::Data> data;
    ma_audio_buffer_ref buffer{};
    ma_sound sound{};
    bool created = false;
    bool paused = false;

    // После остановки системы звук уже отключён от графа и не освобождается.
    ~Impl()
    {
        if (created && core->started) {
            ma_sound_uninit(&sound);
        }
        ma_audio_buffer_ref_uninit(&buffer);
    }
};

bool SoundResource::load(const ResourceFiles& files, const std::string& name, ResourceError& error,
    const ResourceLimits& limits)
{
    std::vector<std::uint8_t> bytes;
    if (!files.readBinary(name, bytes, error, limits.fileBytes)) {
        return false;
    }

    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
    config.encodingFormat = ma_encoding_format_wav;

    ma_decoder decoder;
    if (ma_decoder_init_memory(bytes.data(), bytes.size(), &config, &decoder) != MA_SUCCESS) {
        error = {ResourceErrorCode::InvalidSound, name + ": expected a WAV file."};
        return false;
    }
    const DecoderGuard guard{decoder};

    ma_format format = ma_format_unknown;
    ma_uint32 channels = 0;
    ma_uint32 sampleRate = 0;
    ma_uint64 frameCount = 0;
    if (ma_decoder_get_data_format(&decoder, &format, &channels, &sampleRate, nullptr, 0) != MA_SUCCESS
        || ma_decoder_get_length_in_pcm_frames(&decoder, &frameCount) != MA_SUCCESS
        || format != ma_format_f32 || channels == 0 || sampleRate == 0 || frameCount == 0) {
        error = {ResourceErrorCode::InvalidSound, name + ": unsupported WAV format."};
        return false;
    }
    if (frameCount > limits.decoderBytes / (static_cast<std::uint64_t>(channels) * sizeof(float))) {
        error = {ResourceErrorCode::LimitExceeded, name + ": decoded sound exceeds the memory limit."};
        return false;
    }

    std::vector<float> frames(static_cast<std::size_t>(frameCount * channels));
    ma_uint64 framesRead = 0;
    if (ma_decoder_read_pcm_frames(&decoder, frames.data(), frameCount, &framesRead) != MA_SUCCESS
        || framesRead != frameCount) {
        error = {ResourceErrorCode::InvalidSound, name + ": cannot decode WAV samples."};
        return false;
    }

    auto loaded = std::make_shared<Data>();
    loaded->frames = std::move(frames);
    loaded->sampleRate = sampleRate;
    loaded->channelCount = channels;
    data = std::move(loaded);
    error = {};
    return true;
}

bool SoundResource::loaded() const
{
    return data != nullptr;
}

std::uint32_t SoundResource::sampleRate() const
{
    return data ? data->sampleRate : 0;
}

std::uint32_t SoundResource::channelCount() const
{
    return data ? data->channelCount : 0;
}

std::uint64_t SoundResource::frameCount() const
{
    return data ? data->frames.size() / data->channelCount : 0;
}

AudioSystem::AudioSystem()
    : core(std::make_shared<Core>())
{
}

AudioSystem::~AudioSystem()
{
    stop();
}

bool AudioSystem::start(ResourceError& error)
{
    if (core->started) {
        error = {};
        return true;
    }
    if (ma_engine_init(nullptr, &core->engine) != MA_SUCCESS) {
        error = {ResourceErrorCode::Io, "The audio playback device is unavailable."};
        return false;
    }
    core->started = true;
    ma_engine_set_volume(&core->engine, master);
    error = {};
    return true;
}

bool AudioSystem::available() const
{
    return core->started;
}

bool AudioSystem::deviceInfo(AudioDeviceInfo& result) const
{
    if (!core->started) {
        return false;
    }
    ma_device* device = ma_engine_get_device(&core->engine);
    result.backend = ma_get_backend_name(ma_device_get_context(device)->backend);
    result.sampleRate = ma_engine_get_sample_rate(&core->engine);
    result.channelCount = ma_engine_get_channels(&core->engine);
    return true;
}

void AudioSystem::setMasterVolume(float volume)
{
    master = volume;
    if (core->started) {
        ma_engine_set_volume(&core->engine, volume);
    }
}

float AudioSystem::masterVolume() const
{
    return core->started ? ma_engine_get_volume(&core->engine) : master;
}

void AudioSystem::stop()
{
    if (!core->started) {
        return;
    }
    core->started = false;
    ma_engine_uninit(&core->engine);
}

void AudioSystem::shutdown()
{
    if (!core->started) {
        return;
    }
    stop();
    // Прежние экземпляры остаются связанными со старым ядром и не обращаются
    // к устройству следующего запуска.
    core = std::make_shared<Core>();
}

bool AudioSystem::createInstance(const SoundResource& resource, SoundInstance& result, ResourceError& error)
{
    if (!core->started) {
        error = {ResourceErrorCode::InvalidState, "The audio system is not started."};
        return false;
    }
    if (!resource.data) {
        error = {ResourceErrorCode::InvalidState, "The sound resource is not loaded."};
        return false;
    }

    const SoundResource::Data& data = *resource.data;
    auto impl = std::make_unique<SoundInstance::Impl>();
    impl->core = core;
    impl->data = resource.data;
    if (ma_audio_buffer_ref_init(ma_format_f32, data.channelCount, data.frames.data(),
            data.frames.size() / data.channelCount, &impl->buffer) != MA_SUCCESS) {
        error = {ResourceErrorCode::Io, "Cannot create the sound data source."};
        return false;
    }
    // В этой версии miniaudio частота дискретизации задаётся только полем структуры.
    impl->buffer.sampleRate = data.sampleRate;
    if (ma_sound_init_from_data_source(&core->engine, &impl->buffer,
            MA_SOUND_FLAG_NO_PITCH | MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &impl->sound) != MA_SUCCESS) {
        error = {ResourceErrorCode::Io, "Cannot create the sound instance."};
        return false;
    }
    impl->created = true;
    result.impl = std::move(impl);
    error = {};
    return true;
}

SoundInstance::SoundInstance() = default;

SoundInstance::~SoundInstance() = default;

SoundInstance::SoundInstance(SoundInstance&& other) noexcept = default;

SoundInstance& SoundInstance::operator=(SoundInstance&& other) noexcept = default;

bool SoundInstance::active() const
{
    return impl && impl->core->started;
}

void SoundInstance::play()
{
    if (!active()) {
        return;
    }
    impl->paused = false;
    ma_sound_start(&impl->sound);
}

void SoundInstance::restart()
{
    if (!active()) {
        return;
    }
    impl->paused = false;
    ma_sound_seek_to_pcm_frame(&impl->sound, 0);
    ma_sound_start(&impl->sound);
}

void SoundInstance::pause()
{
    if (!active() || impl->paused || !ma_sound_is_playing(&impl->sound)) {
        return;
    }
    ma_sound_stop(&impl->sound);
    impl->paused = true;
}

void SoundInstance::resume()
{
    if (!active() || !impl->paused) {
        return;
    }
    impl->paused = false;
    ma_sound_start(&impl->sound);
}

void SoundInstance::stop()
{
    if (!active()) {
        return;
    }
    impl->paused = false;
    ma_sound_stop(&impl->sound);
    ma_sound_seek_to_pcm_frame(&impl->sound, 0);
}

void SoundInstance::setLooping(bool looping)
{
    if (!active()) {
        return;
    }
    ma_sound_set_looping(&impl->sound, looping ? MA_TRUE : MA_FALSE);
}

bool SoundInstance::isLooping() const
{
    return active() && ma_sound_is_looping(&impl->sound) != MA_FALSE;
}

void SoundInstance::setVolume(float volume)
{
    if (!active()) {
        return;
    }
    ma_sound_set_volume(&impl->sound, volume);
}

float SoundInstance::volume() const
{
    return active() ? ma_sound_get_volume(&impl->sound) : 0.0F;
}

bool SoundInstance::isPlaying() const
{
    return active() && ma_sound_is_playing(&impl->sound) != MA_FALSE;
}

bool SoundInstance::isPaused() const
{
    return active() && impl->paused;
}

std::uint64_t SoundInstance::positionInFrames() const
{
    ma_uint64 position = 0;
    if (active()) {
        ma_sound_get_cursor_in_pcm_frames(&impl->sound, &position);
    }
    return position;
}
}
