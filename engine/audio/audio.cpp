#include "audio.h"

#include <miniaudio.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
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

// Звуковой узел принадлежит AudioSystem и освобождается в её shutdown до
// ma_engine_uninit. Экземпляр SoundInstance лишь ссылается на этот узел по номеру.
struct SoundVoice
{
    explicit SoundVoice(std::shared_ptr<const SoundData> soundData)
        : data(std::move(soundData))
    {
    }

    ~SoundVoice()
    {
        if (soundReady) {
            ma_sound_uninit(&sound);
        }
        if (bufferReady) {
            ma_audio_buffer_ref_uninit(&buffer);
        }
    }

    SoundVoice(const SoundVoice&) = delete;
    SoundVoice& operator=(const SoundVoice&) = delete;

    bool initialize(ma_engine& owner, ResourceError& error);
    void play();
    void restart();
    void pause();
    void resume();
    void stop();
    void setLooping(bool looping);
    bool isLooping() const;
    void setVolume(float volume);
    float volume() const;
    bool isPlaying() const;
    bool isPaused() const;
    std::uint64_t positionInFrames() const;

    std::shared_ptr<const SoundData> data;
    ma_audio_buffer_ref buffer{};
    ma_sound sound{};
    bool bufferReady = false;
    bool soundReady = false;
    bool paused = false;
};

bool SoundVoice::initialize(ma_engine& owner, ResourceError& error)
{
    if (ma_audio_buffer_ref_init(ma_format_f32, data->channelCount, data->samples.data(),
            data->samples.size() / data->channelCount, &buffer) != MA_SUCCESS) {
        error = {ResourceErrorCode::Io, "Cannot create the sound data source."};
        return false;
    }
    bufferReady = true;
    // В этой версии miniaudio частота дискретизации задаётся только полем структуры.
    buffer.sampleRate = data->sampleRate;
    if (ma_sound_init_from_data_source(&owner, &buffer,
            MA_SOUND_FLAG_NO_PITCH | MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &sound) != MA_SUCCESS) {
        error = {ResourceErrorCode::Io, "Cannot create the sound instance."};
        return false;
    }
    soundReady = true;
    return true;
}

void SoundVoice::play()
{
    paused = false;
    ma_sound_start(&sound);
}

void SoundVoice::restart()
{
    paused = false;
    ma_sound_seek_to_pcm_frame(&sound, 0);
    ma_sound_start(&sound);
}

void SoundVoice::pause()
{
    if (paused || !ma_sound_is_playing(&sound)) {
        return;
    }
    ma_sound_stop(&sound);
    paused = true;
}

void SoundVoice::resume()
{
    if (!paused) {
        return;
    }
    paused = false;
    ma_sound_start(&sound);
}

void SoundVoice::stop()
{
    paused = false;
    ma_sound_stop(&sound);
    ma_sound_seek_to_pcm_frame(&sound, 0);
}

void SoundVoice::setLooping(bool looping)
{
    ma_sound_set_looping(&sound, looping ? MA_TRUE : MA_FALSE);
}

bool SoundVoice::isLooping() const
{
    return ma_sound_is_looping(&sound) != MA_FALSE;
}

void SoundVoice::setVolume(float volume)
{
    ma_sound_set_volume(&sound, volume);
}

float SoundVoice::volume() const
{
    return ma_sound_get_volume(&sound);
}

bool SoundVoice::isPlaying() const
{
    return ma_sound_is_playing(&sound) != MA_FALSE;
}

bool SoundVoice::isPaused() const
{
    return paused;
}

std::uint64_t SoundVoice::positionInFrames() const
{
    ma_uint64 position = 0;
    ma_sound_get_cursor_in_pcm_frames(&sound, &position);
    return position;
}

struct AudioEngine
{
    std::uint64_t createVoice(const SoundResource& resource, ResourceError& error);
    SoundVoice* findVoice(std::uint64_t id);
    void removeVoice(std::uint64_t id);

    ma_engine engine{};
    bool started = false;
    std::uint64_t nextVoiceId = 1;
    std::unordered_map<std::uint64_t, std::unique_ptr<SoundVoice>> voices;
    std::vector<std::uint64_t> oneShots;
};

std::uint64_t AudioEngine::createVoice(const SoundResource& resource, ResourceError& error)
{
    if (!started) {
        error = {ResourceErrorCode::InvalidState, "The audio system is not started."};
        return 0;
    }
    if (!resource.data()) {
        error = {ResourceErrorCode::InvalidState, "The sound resource is not loaded."};
        return 0;
    }
    auto voice = std::make_unique<SoundVoice>(resource.data());
    if (!voice->initialize(engine, error)) {
        return 0;
    }
    const std::uint64_t id = nextVoiceId++;
    voices.emplace(id, std::move(voice));
    error = {};
    return id;
}

SoundVoice* AudioEngine::findVoice(std::uint64_t id)
{
    const auto found = voices.find(id);
    return found == voices.end() ? nullptr : found->second.get();
}

void AudioEngine::removeVoice(std::uint64_t id)
{
    voices.erase(id);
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

SoundInstance::SoundInstance(std::shared_ptr<AudioEngine> owner, std::uint64_t id)
    : engine(std::move(owner))
    , voiceId(id)
{
}

SoundInstance::~SoundInstance()
{
    release();
}

SoundInstance::SoundInstance(SoundInstance&& other) noexcept
    : engine(std::move(other.engine))
    , voiceId(std::exchange(other.voiceId, 0))
{
}

SoundInstance& SoundInstance::operator=(SoundInstance&& other) noexcept
{
    if (this != &other) {
        release();
        engine = std::move(other.engine);
        voiceId = std::exchange(other.voiceId, 0);
    }
    return *this;
}

void SoundInstance::release()
{
    if (voiceId != 0 && engine) {
        engine->removeVoice(voiceId);
    }
    voiceId = 0;
    engine.reset();
}

SoundVoice* SoundInstance::voice() const
{
    if (!engine || !engine->started || voiceId == 0) {
        return nullptr;
    }
    return engine->findVoice(voiceId);
}

void SoundInstance::play()
{
    if (SoundVoice* target = voice()) {
        target->play();
    }
}

void SoundInstance::restart()
{
    if (SoundVoice* target = voice()) {
        target->restart();
    }
}

void SoundInstance::pause()
{
    if (SoundVoice* target = voice()) {
        target->pause();
    }
}

void SoundInstance::resume()
{
    if (SoundVoice* target = voice()) {
        target->resume();
    }
}

void SoundInstance::stop()
{
    if (SoundVoice* target = voice()) {
        target->stop();
    }
}

void SoundInstance::setLooping(bool looping)
{
    if (SoundVoice* target = voice()) {
        target->setLooping(looping);
    }
}

bool SoundInstance::isLooping() const
{
    const SoundVoice* target = voice();
    return target != nullptr && target->isLooping();
}

void SoundInstance::setVolume(float volume)
{
    if (SoundVoice* target = voice()) {
        target->setVolume(volume);
    }
}

float SoundInstance::volume() const
{
    const SoundVoice* target = voice();
    return target != nullptr ? target->volume() : 0.0F;
}

bool SoundInstance::isPlaying() const
{
    const SoundVoice* target = voice();
    return target != nullptr && target->isPlaying();
}

bool SoundInstance::isPaused() const
{
    const SoundVoice* target = voice();
    return target != nullptr && target->isPaused();
}

std::uint64_t SoundInstance::positionInFrames() const
{
    const SoundVoice* target = voice();
    return target != nullptr ? target->positionInFrames() : 0;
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
    engine->oneShots.clear();
    engine->voices.clear();
    ma_engine_uninit(&engine->engine);
}

bool AudioSystem::createInstance(const SoundResource& resource, SoundInstance& result, ResourceError& error)
{
    const std::uint64_t id = engine->createVoice(resource, error);
    if (id == 0) {
        return false;
    }
    result = SoundInstance(engine, id);
    return true;
}

bool AudioSystem::play(const SoundResource& resource, ResourceError& error, float volume)
{
    update();
    const std::uint64_t id = engine->createVoice(resource, error);
    if (id == 0) {
        return false;
    }
    try {
        engine->oneShots.push_back(id);
    } catch (...) {
        engine->removeVoice(id);
        throw;
    }
    SoundVoice& voice = *engine->findVoice(id);
    voice.setVolume(volume);
    voice.play();
    return true;
}

std::size_t AudioSystem::update()
{
    std::size_t released = 0;
    std::vector<std::uint64_t>& oneShots = engine->oneShots;
    for (auto it = oneShots.begin(); it != oneShots.end();) {
        const SoundVoice* voice = engine->findVoice(*it);
        if (voice != nullptr && voice->isPlaying()) {
            ++it;
            continue;
        }
        engine->removeVoice(*it);
        it = oneShots.erase(it);
        ++released;
    }
    return released;
}
}
