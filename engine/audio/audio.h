#pragma once

#include "core/resources.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace NeuexpEngine
{
class SoundInstance;
struct AudioEngine;

// Чередующиеся 32-битные отсчёты в диапазоне [-1, 1]: channelCount отсчётов на кадр.
struct SoundData
{
    std::vector<float> samples;
    std::uint32_t sampleRate = 0;
    std::uint32_t channelCount = 0;
};

// Копии ресурса разделяют одни и те же данные.
class SoundResource
{
public:
    // Поддерживается только WAV. При отказе ресурс не меняется.
    bool load(const ResourceFiles& files, const std::string& name, ResourceError& error,
        const ResourceLimits& limits = {});

    bool loaded() const;
    // У незагруженного ресурса — нули и nullptr.
    std::uint32_t sampleRate() const;
    std::uint32_t channelCount() const;
    std::uint64_t frameCount() const;
    const std::shared_ptr<const SoundData>& data() const;

private:
    std::shared_ptr<const SoundData> soundData;
};

struct AudioDeviceInfo
{
    std::string backend;
    std::uint32_t sampleRate = 0;
    std::uint32_t channelCount = 0;
};

// Удерживает данные ресурса и движок, поэтому может пережить и ресурс, и систему.
// Пустой экземпляр и экземпляр остановленной системы ничего не делают.
class SoundInstance
{
public:
    SoundInstance();
    ~SoundInstance();
    SoundInstance(SoundInstance&& other) noexcept;
    SoundInstance& operator=(SoundInstance&& other) noexcept;
    SoundInstance(const SoundInstance&) = delete;
    SoundInstance& operator=(const SoundInstance&) = delete;

    // play запускает с текущей позиции (доигранный звук — сначала), restart — с начала.
    void play();
    void restart();
    // pause действует только на играющий звук, resume — только на приостановленный.
    void pause();
    void resume();
    // Остановка с возвратом в начало.
    void stop();

    void setLooping(bool looping);
    bool isLooping() const;
    void setVolume(float volume);
    float volume() const;

    bool isPlaying() const;
    bool isPaused() const;
    // Позиция воспроизведения в кадрах ресурса.
    std::uint64_t positionInFrames() const;

private:
    friend class AudioSystem;

    struct Impl;
    bool active() const;

    std::unique_ptr<Impl> impl;
};

class AudioSystem
{
public:
    AudioSystem();
    ~AudioSystem();
    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    // Повторный запуск без остановки ничего не меняет. Если устройство недоступно,
    // возвращает ошибку Io; остальные вызовы остаются безопасными.
    bool start(ResourceError& error);
    bool available() const;
    bool deviceInfo(AudioDeviceInfo& result) const;
    // 0 — тишина, 1 — номинальная громкость, больше 1 — усиление.
    void setMasterVolume(float volume);
    float masterVolume() const;
    // Звук прекращается сразу, а память и устройство освобождаются вместе
    // с последним экземпляром.
    void shutdown();

    // При отказе result не меняется.
    bool createInstance(const SoundResource& resource, SoundInstance& result, ResourceError& error);
    // Одноразовый звук: после окончания его освобождает update().
    bool play(const SoundResource& resource, ResourceError& error, float volume = 1.0F);
    // Вызывается раз в кадр; возвращает число освобождённых звуков.
    std::size_t update();

private:
    std::shared_ptr<AudioEngine> engine;
    std::vector<SoundInstance> oneShots;
    float master = 1.0F;
};
}
