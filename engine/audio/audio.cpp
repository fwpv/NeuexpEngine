#include "audio.h"

#include <miniaudio.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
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

struct AudioEngine
{
    ma_engine engine{};
    // Номер запуска: экземпляры прошлых запусков не обращаются к устройству.
    std::uint64_t generation = 0;
    bool started = false;
    // Созданные экземпляры нужно освободить до ma_engine_uninit, пока движок ещё жив.
    std::vector<SoundInstance::Impl*> instances;
};

struct SoundInstance::Impl
{
    explicit Impl(std::shared_ptr<AudioEngine> engine)
        : engine(std::move(engine))
    {
    }

    std::shared_ptr<AudioEngine> engine;
    std::shared_ptr<const SoundData> data;
    ma_audio_buffer_ref buffer{};
    ma_sound sound{};
    std::uint64_t generation = 0;
    bool bufferReady = false;
    bool soundReady = false;
    bool registered = false;
    bool paused = false;

    bool open(const SoundResource& resource, ResourceError& error);
    // Экземпляр действует, только если создан и относится к текущему запуску системы.
    bool active() const;
    void close();

    ~Impl()
    {
        close();
    }
};

bool SoundInstance::Impl::open(const SoundResource& resource, ResourceError& error)
{
    if (!engine->started) {
        error = {ResourceErrorCode::InvalidState, "The audio system is not started."};
        return false;
    }
    data = resource.data();
    if (!data) {
        error = {ResourceErrorCode::InvalidState, "The sound resource is not loaded."};
        return false;
    }
    if (ma_audio_buffer_ref_init(ma_format_f32, data->channelCount, data->samples.data(),
            data->samples.size() / data->channelCount, &buffer) != MA_SUCCESS) {
        error = {ResourceErrorCode::Io, "Cannot create the sound data source."};
        return false;
    }
    bufferReady = true;
    // В этой версии miniaudio частота дискретизации задаётся только полем структуры.
    buffer.sampleRate = data->sampleRate;
    if (ma_sound_init_from_data_source(&engine->engine, &buffer,
            MA_SOUND_FLAG_NO_PITCH | MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &sound) != MA_SUCCESS) {
        error = {ResourceErrorCode::Io, "Cannot create the sound instance."};
        return false;
    }
    generation = engine->generation;
    soundReady = true;
    engine->instances.push_back(this);
    registered = true;
    error = {};
    return true;
}

bool SoundInstance::Impl::active() const
{
    return soundReady && engine->started && engine->generation == generation;
}

void SoundInstance::Impl::close()
{
    // Звуковые узлы освобождаются, пока ma_engine ещё существует. После остановки
    // системы они уже освобождены, поэтому повторный вызов close ничего не делает.
    if (soundReady && engine->generation == generation) {
        ma_sound_uninit(&sound);
    }
    soundReady = false;
    if (bufferReady) {
        ma_audio_buffer_ref_uninit(&buffer);
        bufferReady = false;
    }
    if (registered) {
        std::vector<Impl*>& instances = engine->instances;
        const auto found = std::find(instances.begin(), instances.end(), this);
        if (found != instances.end()) {
            instances.erase(found);
        }
        registered = false;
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

SoundInstance::SoundInstance() = default;

SoundInstance::SoundInstance(std::shared_ptr<AudioEngine> engine, const SoundResource& resource, ResourceError& error)
    : impl(std::make_unique<Impl>(std::move(engine)))
{
    impl->open(resource, error);
}

SoundInstance::~SoundInstance() = default;

SoundInstance::SoundInstance(SoundInstance&& other) noexcept = default;

SoundInstance& SoundInstance::operator=(SoundInstance&& other) noexcept = default;

bool SoundInstance::active() const
{
    return impl && impl->active();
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

AudioSystem::AudioSystem()
    : engine(std::make_shared<AudioEngine>())
{
}

AudioSystem::~AudioSystem()
{
    shutdown();
}

bool AudioSystem::start(ResourceError& error)
{
    if (engine->started) {
        error = {};
        return true;
    }
    engine->generation += 1;
    if (ma_engine_init(nullptr, &engine->engine) != MA_SUCCESS) {
        error = {ResourceErrorCode::Io, "The audio playback device is unavailable."};
        return false;
    }
    engine->started = true;
    ma_engine_set_volume(&engine->engine, master);
    error = {};
    return true;
}

bool AudioSystem::available() const
{
    return engine->started;
}

bool AudioSystem::deviceInfo(AudioDeviceInfo& result) const
{
    if (!engine->started) {
        return false;
    }
    ma_device* device = ma_engine_get_device(&engine->engine);
    result.backend = ma_get_backend_name(ma_device_get_context(device)->backend);
    result.sampleRate = ma_engine_get_sample_rate(&engine->engine);
    result.channelCount = ma_engine_get_channels(&engine->engine);
    return true;
}

void AudioSystem::setMasterVolume(float volume)
{
    master = volume;
    if (engine->started) {
        ma_engine_set_volume(&engine->engine, volume);
    }
}

float AudioSystem::masterVolume() const
{
    return engine->started ? ma_engine_get_volume(&engine->engine) : master;
}

void AudioSystem::shutdown()
{
    if (!engine->started) {
        return;
    }
    engine->started = false;
    while (!engine->instances.empty()) {
        engine->instances.back()->close();
    }
    oneShots.clear();
    engine->generation += 1;
    ma_engine_uninit(&engine->engine);
}

bool AudioSystem::createInstance(const SoundResource& resource, SoundInstance& result, ResourceError& error)
{
    SoundInstance created(engine, resource, error);
    if (error.code != ResourceErrorCode::None) {
        return false;
    }
    result = std::move(created);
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
    const auto finished = [](const SoundInstance& instance) { return !instance.isPlaying(); };
    const auto first = std::remove_if(oneShots.begin(), oneShots.end(), finished);
    const auto kept = static_cast<std::size_t>(std::distance(oneShots.begin(), first));
    const std::size_t released = oneShots.size() - kept;
    oneShots.erase(first, oneShots.end());
    return released;
}
}
