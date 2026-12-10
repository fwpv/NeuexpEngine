#pragma once

#include "core/resources.h"

#include <cstdint>
#include <memory>
#include <string>

namespace NeuexpEngine
{
class AudioSystem;
class SoundInstance;

// Звук, декодированный в память. Загрузка не зависит от аудиоустройства. Копии
// ресурса и все экземпляры его воспроизведения разделяют одни и те же данные.
class SoundResource
{
public:
    // Декодирует WAV из каталога ресурсов в 32-битные отсчёты с частотой и числом
    // каналов исходного файла. При отказе ресурс не меняется, error заменяется.
    bool load(const ResourceFiles& files, const std::string& name, ResourceError& error,
        const ResourceLimits& limits = {});

    bool loaded() const;
    // Частота дискретизации и число каналов; ноль у незагруженного ресурса.
    std::uint32_t sampleRate() const;
    std::uint32_t channelCount() const;
    // Число кадров: отсчётов одного канала.
    std::uint64_t frameCount() const;

private:
    friend class AudioSystem;
    friend class SoundInstance;
    struct Data;
    std::shared_ptr<const Data> data;
};

// Параметры открытого устройства воспроизведения.
struct AudioDeviceInfo
{
    std::string backend;
    std::uint32_t sampleRate = 0;
    std::uint32_t channelCount = 0;
};

// Устройство воспроизведения и общая громкость. Микширование, согласование
// частоты и числа каналов выполняет miniaudio.
class AudioSystem
{
public:
    AudioSystem();
    ~AudioSystem();
    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    // Открывает устройство воспроизведения по умолчанию. Повторный запуск без
    // остановки ничего не меняет. Недоступное устройство — ошибка Io; система
    // остаётся пригодной для вызовов, но звука не будет.
    bool start(ResourceError& error);
    bool available() const;
    // Сведения об устройстве; false, если устройство не открыто.
    bool deviceInfo(AudioDeviceInfo& result) const;
    // 0 — тишина, 1 — номинальная громкость, больше 1 — усиление.
    void setMasterVolume(float volume);
    float masterVolume() const;
    // Останавливает устройство. Экземпляры, созданные до остановки, перестают
    // звучать и больше ничего не делают; уничтожать их можно в любом порядке.
    void shutdown();

    // Создаёт независимый экземпляр воспроизведения ресурса. При отказе result
    // не меняется.
    bool createInstance(const SoundResource& resource, SoundInstance& result, ResourceError& error);

private:
    friend class SoundInstance;
    struct Core;
    void stop();
    std::shared_ptr<Core> core;
    float master = 1.0F;
};

// Независимый экземпляр воспроизведения одного ресурса. Пустой экземпляр и
// экземпляр остановленной системы ничего не делают.
class SoundInstance
{
public:
    SoundInstance();
    ~SoundInstance();
    SoundInstance(SoundInstance&& other) noexcept;
    SoundInstance& operator=(SoundInstance&& other) noexcept;
    SoundInstance(const SoundInstance&) = delete;
    SoundInstance& operator=(const SoundInstance&) = delete;

    // Запуск с текущей позиции; доигранный звук начинается сначала.
    void play();
    // Запуск с начала независимо от текущей позиции.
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
    friend class AudioSystem;
    struct Impl;
    bool active() const;
    std::unique_ptr<Impl> impl;
};
}
