#include "audio/audio.h"
#include "audio_lifetime_hooks.h"
#include "core/resources.h"

#undef ma_engine_init
#undef ma_engine_uninit
#include <miniaudio.h>

#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace
{
std::mutex allocationMutex;
std::unordered_map<void*, std::size_t> allocations;
}

namespace AudioLifetimeTest
{
void* allocate(std::size_t size)
{
    void* memory = std::malloc(size);
    if (memory != nullptr) {
        const std::lock_guard<std::mutex> lock(allocationMutex);
        allocations.emplace(memory, size);
    }
    return memory;
}

void* reallocate(void* memory, std::size_t size)
{
    if (memory == nullptr) {
        return allocate(size);
    }
    if (size == 0) {
        deallocate(memory);
        return nullptr;
    }
    void* moved = std::realloc(memory, size);
    if (moved != nullptr) {
        const std::lock_guard<std::mutex> lock(allocationMutex);
        allocations.erase(memory);
        allocations[moved] = size;
    }
    return moved;
}

void deallocate(void* memory)
{
    if (memory == nullptr) {
        return;
    }
    {
        const std::lock_guard<std::mutex> lock(allocationMutex);
        allocations.erase(memory);
    }
    std::free(memory);
}

std::size_t allocationCount()
{
    const std::lock_guard<std::mutex> lock(allocationMutex);
    return allocations.size();
}

std::size_t allocationBytes()
{
    const std::lock_guard<std::mutex> lock(allocationMutex);
    std::size_t bytes = 0;
    for (const auto& allocation : allocations) {
        bytes += allocation.second;
    }
    return bytes;
}
}

extern "C" ma_result neuexp_audio_lifetime_engine_init(const ma_engine_config* requested, ma_engine* engine)
{
    ma_engine_config config = ma_engine_config_init();
    if (requested != nullptr) {
        config = *requested;
    }
    config.noDevice = MA_TRUE;
    if (config.channels == 0) {
        config.channels = 2;
    }
    if (config.sampleRate == 0) {
        config.sampleRate = 48000;
    }
    ma_resource_manager_config resourceManagerConfig = ma_resource_manager_config_init();
    resourceManagerConfig.decodedFormat = ma_format_f32;
    resourceManagerConfig.decodedSampleRate = config.sampleRate;
    resourceManagerConfig.jobThreadCount = 0;
    resourceManagerConfig.flags |= MA_RESOURCE_MANAGER_FLAG_NO_THREADING;
    auto* resourceManager = new ma_resource_manager;
    ma_result result = ma_resource_manager_init(&resourceManagerConfig, resourceManager);
    if (result != MA_SUCCESS) {
        delete resourceManager;
        return result;
    }
    config.pResourceManager = resourceManager;
    result = ma_engine_init(&config, engine);
    if (result != MA_SUCCESS) {
        ma_resource_manager_uninit(resourceManager);
        delete resourceManager;
    }
    return result;
}

extern "C" void neuexp_audio_lifetime_engine_uninit(ma_engine* engine)
{
    ma_resource_manager* resourceManager = ma_engine_get_resource_manager(engine);
    ma_engine_uninit(engine);
    ma_resource_manager_uninit(resourceManager);
    delete resourceManager;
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

void checkNoLeaks(const char* phase)
{
    const std::size_t count = AudioLifetimeTest::allocationCount();
    const std::size_t bytes = AudioLifetimeTest::allocationBytes();
    require(count == 0 && bytes == 0,
        std::string(phase) + ": miniaudio still holds " + std::to_string(count)
            + " allocations (" + std::to_string(bytes) + " bytes).");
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
        checkNoLeaks("After decoding the resource");

        AudioSystem system;
        check(system.start(error), error);
        system.setMasterVolume(0.0F);
        const std::size_t engineAllocations = AudioLifetimeTest::allocationCount();
        {
            SoundInstance temporary;
            check(system.createInstance(sound, temporary, error), error);
            require(AudioLifetimeTest::allocationCount() > engineAllocations,
                "The system created an instance without allocating a sound node.");
            temporary.play();
        }
        require(AudioLifetimeTest::allocationCount() == engineAllocations,
            "Destroying an instance did not release its sound node.");

        // Без внешних экземпляров остановка сразу освобождает всё.
        check(system.play(sound, error), error);
        system.shutdown();
        checkNoLeaks("After stopping the system without instances");

        check(system.start(error), error);
        system.setMasterVolume(0.0F);
        SoundInstance survivor;
        SoundInstance second;
        check(system.createInstance(sound, survivor, error), error);
        check(system.createInstance(sound, second, error), error);
        survivor.play();
        second.play();
        check(system.play(sound, error), error);
        require(AudioLifetimeTest::allocationCount() > 0, "The started system has no miniaudio allocations.");

        system.shutdown();
        require(!system.available() && !survivor.isPlaying() && !second.isPlaying(),
            "Stopping the system did not deactivate its instances.");

        second = SoundInstance{};
        survivor = SoundInstance{};
        checkNoLeaks("After destroying the stopped instances");

        check(system.start(error), error);
        system.setMasterVolume(0.0F);
        SoundInstance restarted;
        check(system.createInstance(sound, restarted, error), error);
        restarted.play();
        system.shutdown();

        // Экземпляр прошлого запуска переживает новый запуск и остаётся неактивным.
        check(system.start(error), error);
        system.setMasterVolume(0.0F);
        restarted.play();
        require(!restarted.isPlaying(), "An instance of the previous run started playing.");
        check(system.play(sound, error), error);
        system.shutdown();
        restarted = SoundInstance{};
        checkNoLeaks("After destroying the last instance");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
