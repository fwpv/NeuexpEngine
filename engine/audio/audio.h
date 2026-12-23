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

// Тип определён в audio.cpp: вне звукового модуля его нельзя создать или использовать.
struct AudioEngine;

// Чередующиеся 32-битные отсчёты в диапазоне [-1, 1]: channelCount отсчётов на кадр.
struct SoundData
{
    std::vector<float> samples;
    std::uint32_t sampleRate = 0;
    std::uint32_t channelCount = 0;
};

// Копии ресурса разделяют одни и те же данные, поэтому экземпляры воспроизведения
// не зависят от времени жизни ресурса.
class SoundResource
{
public:
    // Декодирует WAV в 32-битные отсчёты с частотой и числом каналов файла.
    // При отказе ресурс не меняется, error заменяется.
    bool load(const ResourceFiles& files, const std::string& name, ResourceError& error,
        const ResourceLimits& limits = {});

    bool loaded() const;
    // Частота дискретизации, число каналов и число кадров (отсчётов одного канала);
    // ноль у незагруженного ресурса.
    std::uint32_t sampleRate() const;
    std::uint32_t channelCount() const;
    std::uint64_t frameCount() const;
    // Данные ресурса; nullptr у незагруженного ресурса.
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

// Независимый экземпляр воспроизведения одного ресурса. Держит данные ресурса и
// состояние системы, поэтому его можно уничтожать в любом порядке. Пустой
// экземпляр и экземпляр остановленной системы ничего не делают.
class SoundInstance
{
public:
    SoundInstance();
    // Служебный конструктор AudioSystem: тип AudioEngine определён в audio.cpp,
    // снаружи модуля его не создать. При отказе экземпляр остаётся пустым, error заменяется.
    SoundInstance(std::shared_ptr<AudioEngine> engine, const SoundResource& resource, ResourceError& error);
    ~SoundInstance();
    SoundInstance(SoundInstance&& other) noexcept;
    SoundInstance& operator=(SoundInstance&& other) noexcept;
    SoundInstance(const SoundInstance&) = delete;
    SoundInstance& operator=(const SoundInstance&) = delete;

    // play запускает с текущей позиции (доигранный звук — сначала), restart — с начала.
    void play();
    void restart();
    // Пауза сохраняет позицию, resume продолжает с неё. Пауза неиграющего звука
    // ничего не меняет.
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
    struct Impl;
    friend struct AudioEngine;
    bool active() const;
    std::unique_ptr<Impl> impl;
};

// Микширование, согласование частоты и числа каналов выполняет miniaudio.
class AudioSystem
{
public:
    AudioSystem();
    ~AudioSystem();
    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    // Устройство по умолчанию. Повторный запуск без остановки ничего не меняет.
    // Недоступное устройство — ошибка Io; вызовы остаются безопасными, но звука не будет.
    bool start(ResourceError& error);
    bool available() const;
    // false, если устройство не открыто.
    bool deviceInfo(AudioDeviceInfo& result) const;
    // 0 — тишина, 1 — номинальная громкость, больше 1 — усиление.
    void setMasterVolume(float volume);
    float masterVolume() const;
    // Экземпляры, созданные до остановки, перестают звучать и больше ничего не делают.
    void shutdown();

    // При отказе result не меняется.
    bool createInstance(const SoundResource& resource, SoundInstance& result, ResourceError& error);
    // Одноразовое воспроизведение: система создаёт экземпляр и освобождает по окончании.
    bool play(const SoundResource& resource, ResourceError& error, float volume = 1.0F);
    // Освобождает доигравшие одноразовые звуки и возвращает их число; вызывается раз в кадр.
    std::size_t update();

private:
    std::shared_ptr<AudioEngine> engine;
    std::vector<SoundInstance> oneShots;
    float master = 1.0F;
};
}
