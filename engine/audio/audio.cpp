#include "audio.h"

#include <miniaudio.h>

#include <algorithm>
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

bool decodeWav(const std::vector<std::uint8_t>& bytes, const std::string& name,
    const ResourceLimits& limits, SoundData& result, ResourceError& error)
{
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

    const std::uint64_t bytesPerFrame = static_cast<std::uint64_t>(channels) * sizeof(float);
    if (frameCount > limits.decoderBytes / bytesPerFrame) {
        error = {ResourceErrorCode::LimitExceeded, name + ": decoded sound exceeds the memory limit."};
        return false;
    }

    std::vector<float> samples(static_cast<std::size_t>(frameCount * channels));
    ma_uint64 framesRead = 0;
    if (ma_decoder_read_pcm_frames(&decoder, samples.data(), frameCount, &framesRead) != MA_SUCCESS
        || framesRead != frameCount) {
        error = {ResourceErrorCode::InvalidSound, name + ": cannot decode WAV samples."};
        return false;
    }

    result.samples = std::move(samples);
    result.sampleRate = sampleRate;
    result.channelCount = channels;
    error = {};
    return true;
}
}

bool SoundResource::load(const ResourceFiles& files, const std::string& name, ResourceError& error,
    const ResourceLimits& limits)
{
    std::vector<std::uint8_t> bytes;
    if (!files.readBinary(name, bytes, error, limits.fileBytes)) {
        return false;
    }
    auto decoded = std::make_shared<SoundData>();
    if (!decodeWav(bytes, name, limits, *decoded, error)) {
        return false;
    }
    soundData = std::move(decoded);
    error = {};
    return true;
}

bool SoundResource::loaded() const
{
    return soundData != nullptr;
}

std::uint32_t SoundResource::sampleRate() const
{
    return soundData ? soundData->sampleRate : 0;
}

std::uint32_t SoundResource::channelCount() const
{
    return soundData ? soundData->channelCount : 0;
}

std::uint64_t SoundResource::frameCount() const
{
    return soundData ? soundData->samples.size() / soundData->channelCount : 0;
}

const std::shared_ptr<const SoundData>& SoundResource::data() const
{
    return soundData;
}

// Движок освобождается вместе с последним владельцем: системой или экземпляром звука.
struct AudioEngine
{
    AudioEngine() = default;
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    ~AudioEngine()
    {
        if (initialized) {
            ma_engine_uninit(&handle);
        }
    }

    ma_engine handle{};
    bool initialized = false;
    // Сбрасывается в shutdown: оставшиеся экземпляры больше ничего не делают.
    bool running = false;
};

struct SoundInstance::Impl
{
    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    ~Impl()
    {
        if (initialized) {
            ma_sound_uninit(&sound);
            ma_audio_buffer_ref_uninit(&buffer);
        }
    }

    // miniaudio требует, чтобы движок и отсчёты жили дольше звука.
    std::shared_ptr<AudioEngine> engine;
    std::shared_ptr<const SoundData> data;
    ma_audio_buffer_ref buffer{};
    ma_sound sound{};
    bool initialized = false;
    bool paused = false;
};

SoundInstance::SoundInstance() = default;
SoundInstance::~SoundInstance() = default;
SoundInstance::SoundInstance(SoundInstance&& other) noexcept = default;
SoundInstance& SoundInstance::operator=(SoundInstance&& other) noexcept = default;

bool SoundInstance::active() const
{
    return impl && impl->engine->running;
}

void SoundInstance::play()
{
    if (active()) {
        impl->paused = false;
        ma_sound_start(&impl->sound);
    }
}

void SoundInstance::restart()
{
    if (active()) {
        ma_sound_seek_to_pcm_frame(&impl->sound, 0);
        play();
    }
}

void SoundInstance::pause()
{
    if (isPlaying()) {
        ma_sound_stop(&impl->sound);
        impl->paused = true;
    }
}

void SoundInstance::resume()
{
    if (isPaused()) {
        play();
    }
}

void SoundInstance::stop()
{
    if (active()) {
        impl->paused = false;
        ma_sound_stop(&impl->sound);
        ma_sound_seek_to_pcm_frame(&impl->sound, 0);
    }
}

void SoundInstance::setLooping(bool looping)
{
    if (active()) {
        ma_sound_set_looping(&impl->sound, looping ? MA_TRUE : MA_FALSE);
    }
}

bool SoundInstance::isLooping() const
{
    return active() && ma_sound_is_looping(&impl->sound) != MA_FALSE;
}

void SoundInstance::setVolume(float volume)
{
    if (active()) {
        ma_sound_set_volume(&impl->sound, volume);
    }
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

AudioSystem::AudioSystem() = default;

AudioSystem::~AudioSystem()
{
    shutdown();
}

bool AudioSystem::start(ResourceError& error)
{
    error = {};
    if (engine) {
        return true;
    }
    auto created = std::make_shared<AudioEngine>();
    if (ma_engine_init(nullptr, &created->handle) != MA_SUCCESS) {
        error = {ResourceErrorCode::Io, "The audio playback device is unavailable."};
        return false;
    }
    created->initialized = true;
    created->running = true;
    engine = std::move(created);
    ma_engine_set_volume(&engine->handle, master);
    return true;
}

bool AudioSystem::available() const
{
    return engine != nullptr;
}

bool AudioSystem::deviceInfo(AudioDeviceInfo& result) const
{
    if (!engine) {
        return false;
    }
    ma_device* device = ma_engine_get_device(&engine->handle);
    result.backend = ma_get_backend_name(ma_device_get_context(device)->backend);
    result.sampleRate = ma_engine_get_sample_rate(&engine->handle);
    result.channelCount = ma_engine_get_channels(&engine->handle);
    return true;
}

void AudioSystem::setMasterVolume(float volume)
{
    master = volume;
    if (engine) {
        ma_engine_set_volume(&engine->handle, volume);
    }
}

float AudioSystem::masterVolume() const
{
    return master;
}

void AudioSystem::shutdown()
{
    if (!engine) {
        return;
    }
    oneShots.clear();
    engine->running = false;
    // Устройство замолкает сразу, даже если движок ещё удерживают экземпляры.
    ma_engine_stop(&engine->handle);
    engine.reset();
}

bool AudioSystem::createInstance(const SoundResource& resource, SoundInstance& result, ResourceError& error)
{
    if (!engine) {
        error = {ResourceErrorCode::InvalidState, "The audio system is not started."};
        return false;
    }
    if (!resource.loaded()) {
        error = {ResourceErrorCode::InvalidState, "The sound resource is not loaded."};
        return false;
    }
    auto created = std::make_unique<SoundInstance::Impl>();
    created->engine = engine;
    created->data = resource.data();
    if (ma_audio_buffer_ref_init(ma_format_f32, resource.channelCount(), created->data->samples.data(),
            resource.frameCount(), &created->buffer) != MA_SUCCESS) {
        error = {ResourceErrorCode::Io, "Cannot create the sound data source."};
        return false;
    }
    // В этой версии miniaudio частота дискретизации задаётся только полем структуры.
    created->buffer.sampleRate = resource.sampleRate();
    if (ma_sound_init_from_data_source(&engine->handle, &created->buffer,
            MA_SOUND_FLAG_NO_PITCH | MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &created->sound) != MA_SUCCESS) {
        ma_audio_buffer_ref_uninit(&created->buffer);
        error = {ResourceErrorCode::Io, "Cannot create the sound instance."};
        return false;
    }
    created->initialized = true;
    result.impl = std::move(created);
    error = {};
    return true;
}

bool AudioSystem::play(const SoundResource& resource, ResourceError& error, float volume)
{
    update();
    SoundInstance instance;
    if (!createInstance(resource, instance, error)) {
        return false;
    }
    instance.setVolume(volume);
    instance.play();
    oneShots.push_back(std::move(instance));
    return true;
}

std::size_t AudioSystem::update()
{
    const std::size_t before = oneShots.size();
    oneShots.erase(std::remove_if(oneShots.begin(), oneShots.end(),
        [](const SoundInstance& instance) { return !instance.isPlaying(); }), oneShots.end());
    return before - oneShots.size();
}
}
