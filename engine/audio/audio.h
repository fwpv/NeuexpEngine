#pragma once

#include "core/resources.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace NeuexpEngine
{
class SoundInstance;

// Открытое устройство воспроизведения. Тип определён в audio.cpp: вне звукового
// модуля его нельзя создать или использовать.
struct AudioEngine;

// Звук, декодированный в память. Владеет своими данными, не копируется и не
// перемещается: экземпляры воспроизведения ссылаются на сам ресурс.
class SoundResource
{
public:
    SoundResource() = default;
    SoundResource(const SoundResource&) = delete;
    SoundResource& operator=(const SoundResource&) = delete;

    // Декодирует WAV из каталога ресурсов в 32-битные отсчёты с частотой и числом
    // каналов исходного файла. Загрузить ресурс можно один раз: данные не меняются.
    bool load(const ResourceFiles& files, const std::string& name, ResourceError& error,
        const ResourceLimits& limits = {});

    bool loaded() const;
    // Частота дискретизации и число каналов; ноль у незагруженного ресурса.
    std::uint32_t sampleRate() const;
    std::uint32_t channelCount() const;
    // Число кадров: отсчётов одного канала.
    std::uint64_t frameCount() const;
    // Чередующиеся отсчёты в диапазоне [-1, 1]: channelCount отсчётов на кадр.
    const std::vector<float>& samples() const;

private:
    std::vector<float> frames;
    std::uint32_t rate = 0;
    std::uint32_t channels = 0;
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
    // звучать и больше ничего не делают.
    void shutdown();

    // Создаёт независимый экземпляр воспроизведения ресурса. При отказе result
    // не меняется.
    bool createInstance(const SoundResource& resource, SoundInstance& result, ResourceError& error);

private:
    std::unique_ptr<AudioEngine> engine;
    float master = 1.0F;
};

// Независимый экземпляр воспроизведения одного ресурса. Не владеет ни ресурсом,
// ни системой: они должны жить дольше экземпляра. Пустой экземпляр и экземпляр
// остановленной системы ничего не делают.
class SoundInstance
{
public:
    SoundInstance();
    // Создаёт экземпляр на открытом устройстве. При отказе экземпляр остаётся
    // пустым, error заменяется. Конструктор предназначен для AudioSystem:
    // тип AudioEngine определён в audio.cpp.
    SoundInstance(AudioEngine& engine, const SoundResource& resource, ResourceError& error);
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
    struct Impl;
    bool active() const;
    std::unique_ptr<Impl> impl;
};
}
