#include "audio/audio.h"
#include "core/resources.h"

#include <miniaudio.h>

#include <iostream>
#include <stdexcept>
#include <string>

// Принудительно включённый audio_errors_override.h переименовал две функции
// miniaudio; их настоящие объявления нужны заглушкам ниже.
#undef ma_engine_init
#undef ma_sound_init_from_data_source
extern "C" ma_result ma_engine_init(const ma_engine_config* pConfig, ma_engine* pEngine);
extern "C" ma_result ma_sound_init_from_data_source(ma_engine* pEngine, ma_data_source* pDataSource,
    ma_uint32 flags, ma_sound_group* pGroup, ma_sound* pSound);

namespace
{
bool engineAvailable = false;
bool soundAvailable = false;
}

extern "C" ma_result neuexp_audio_test_engine_init(const ma_engine_config* pConfig, ma_engine* pEngine)
{
    return engineAvailable ? ma_engine_init(pConfig, pEngine) : MA_NO_DEVICE;
}

extern "C" ma_result neuexp_audio_test_sound_init(ma_engine* pEngine, ma_data_source* pDataSource,
    ma_uint32 flags, ma_sound_group* pGroup, ma_sound* pSound)
{
    return soundAvailable ? ma_sound_init_from_data_source(pEngine, pDataSource, flags, pGroup, pSound) : MA_ERROR;
}

namespace
{
using namespace NeuexpEngine;

void require(bool condition, const std::string& message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void check(bool success, const ResourceError& error)
{
    require(success && error.code == ResourceErrorCode::None, error.message);
}

// Недоступное устройство: система сообщает об ошибке и остаётся пригодной для вызовов.
void checkUnavailableDevice(const SoundResource& sound)
{
    ResourceError error;
    AudioSystem system;
    require(!system.start(error) && error.code == ResourceErrorCode::Io && !error.message.empty(),
        "An unavailable device was accepted.");
    require(!system.available(), "A system without a device is available.");
    AudioDeviceInfo info;
    require(!system.deviceInfo(info), "A system without a device reports device info.");
    SoundInstance instance;
    require(!system.createInstance(sound, instance, error) && error.code == ResourceErrorCode::InvalidState,
        "A system without a device created an instance.");
    instance.play();
    instance.restart();
    instance.pause();
    instance.resume();
    instance.stop();
    instance.setLooping(true);
    instance.setVolume(0.5F);
    require(!instance.isPlaying() && !instance.isPaused() && !instance.isLooping() && instance.volume() == 0.0F
        && instance.positionInFrames() == 0, "An instance without a device reports state.");
    system.shutdown();
}

// Отказ создания звука не оставляет полуготовый экземпляр. Без настоящего
// устройства часть пропускается: для неё нужен запущенный движок miniaudio.
void checkSoundFailure(const SoundResource& sound)
{
    ResourceError error;
    engineAvailable = true;
    soundAvailable = false;
    AudioSystem system;
    if (!system.start(error)) {
        std::cout << "Skipped: sound creation failure, " << error.message << '\n';
        return;
    }
    // Тест не должен звучать: общая громкость ставится в ноль до запуска первого звука.
    system.setMasterVolume(0.0F);
    require(system.masterVolume() == 0.0F, "The test system is not silent.");
    SoundInstance instance;
    require(!system.createInstance(sound, instance, error) && error.code == ResourceErrorCode::Io,
        "A failed sound instance was accepted.");
    instance.play();
    instance.stop();
    require(!instance.isPlaying() && instance.volume() == 0.0F && instance.positionInFrames() == 0,
        "A failed sound instance reports state.");

    soundAvailable = true;
    check(system.createInstance(sound, instance, error), error);
    instance.play();
    require(instance.isPlaying(), "The next sound instance was not created.");
}
}

int main()
{
    try {
        ResourceError error;
        ResourceFiles assets;
        check(assets.initialize(error), error);
        SoundResource sound;
        check(sound.load(assets, "tone_22050_mono.wav", error), error);
        checkUnavailableDevice(sound);
        checkSoundFailure(sound);
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
