#include "audio/audio.h"
#include "core/resources.h"
#include "temp_directory.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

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

void putTag(std::vector<std::uint8_t>& bytes, std::size_t offset, const char* tag, std::size_t length)
{
    for (std::size_t index = 0; index < length; ++index) {
        bytes[offset + index] = static_cast<std::uint8_t>(tag[index]);
    }
}

void put32(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value)
{
    for (std::size_t index = 0; index < 4; ++index) {
        bytes[offset + index] = static_cast<std::uint8_t>(value >> (8 * index));
    }
}

void put16(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint16_t value)
{
    bytes[offset] = static_cast<std::uint8_t>(value & 0xFFU);
    bytes[offset + 1] = static_cast<std::uint8_t>(value >> 8);
}

// PCM WAV 16 бит с синусоидой 440 Гц: заголовок RIFF и отсчёты.
std::vector<std::uint8_t> makeWav(std::uint32_t sampleRate, std::uint32_t channels, std::uint32_t frames)
{
    const std::uint32_t dataBytes = frames * channels * 2;
    std::vector<std::uint8_t> bytes(44 + dataBytes);
    putTag(bytes, 0, "RIFF", 4);
    put32(bytes, 4, 36 + dataBytes);
    putTag(bytes, 8, "WAVEfmt ", 8);
    put32(bytes, 16, 16);
    put16(bytes, 20, 1);
    put16(bytes, 22, static_cast<std::uint16_t>(channels));
    put32(bytes, 24, sampleRate);
    put32(bytes, 28, sampleRate * channels * 2);
    put16(bytes, 32, static_cast<std::uint16_t>(channels * 2));
    put16(bytes, 34, 16);
    putTag(bytes, 36, "data", 4);
    put32(bytes, 40, dataBytes);
    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        const double phase = 2.0 * 3.14159265358979323846 * 440.0 * frame / sampleRate;
        const auto sample = static_cast<std::uint16_t>(std::lround(std::sin(phase) * 12000.0));
        for (std::uint32_t channel = 0; channel < channels; ++channel) {
            put16(bytes, 44 + static_cast<std::size_t>(frame * channels + channel) * 2, sample);
        }
    }
    return bytes;
}

void writeFile(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes)
{
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    require(output.good(), "Cannot write the test sound.");
}

// Каталог с двумя звуками разной частоты и числа каналов.
class SoundFiles
{
public:
    SoundFiles()
    {
        writeFile(directory.path() / "mono_22050.wav", makeWav(22050, 1, 11025));
        writeFile(directory.path() / "stereo_48000.wav", makeWav(48000, 2, 24000));
        ResourceError error;
        check(files.initialize(error, directory.path()), error);
    }

    ResourceFiles files;

private:
    TestSupport::TempDirectory directory{"neuexp_audio_"};
};

bool waitFor(const std::function<bool()>& condition)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
    while (!condition()) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return true;
}

// Позиция экземпляра растёт со скоростью частоты дискретизации ресурса.
bool advancesAtRate(SoundInstance& instance, std::uint32_t sampleRate)
{
    instance.restart();
    const auto begin = std::chrono::steady_clock::now();
    const std::uint64_t start = instance.positionInFrames();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    const double advanced = static_cast<double>(instance.positionInFrames() - start);
    return advanced > seconds * sampleRate * 0.5 && advanced < seconds * sampleRate * 1.5;
}

void checkResources()
{
    ResourceError error;
    ResourceFiles assets;
    SoundResource sound;
    require(!sound.loaded() && sound.sampleRate() == 0 && sound.channelCount() == 0 && sound.frameCount() == 0,
        "An empty resource reports sound data.");
    require(!sound.load(assets, "pcm_s16_stereo.wav", error) && error.code == ResourceErrorCode::InvalidState,
        "Uninitialized file system accepted a sound.");
    check(assets.initialize(error), error);
    check(sound.load(assets, "pcm_s16_stereo.wav", error), error);
    require(sound.loaded() && sound.sampleRate() == 48000 && sound.channelCount() == 2 && sound.frameCount() == 4,
        "PCM WAV format or length differs from the file.");
    const SoundResource copy = sound;
    require(copy.loaded() && copy.frameCount() == 4, "A copy of the resource lost its data.");

    const SoundFiles generated;
    SoundResource tone;
    check(tone.load(generated.files, "mono_22050.wav", error), error);
    require(tone.sampleRate() == 22050 && tone.channelCount() == 1 && tone.frameCount() == 11025,
        "Mono WAV format or length differs from the file.");
    check(tone.load(generated.files, "stereo_48000.wav", error), error);
    require(tone.sampleRate() == 48000 && tone.channelCount() == 2 && tone.frameCount() == 24000,
        "Stereo WAV format or length differs from the file.");

    const std::uint64_t preserved = tone.frameCount();
    require(!tone.load(assets, "missing.wav", error) && error.code == ResourceErrorCode::Io
        && tone.frameCount() == preserved, "Missing file accepted or resource overwritten.");
    require(!tone.load(assets, "truncated.wav", error) && error.code == ResourceErrorCode::InvalidSound
        && tone.frameCount() == preserved, "Truncated WAV accepted or resource overwritten.");
    require(!tone.load(assets, "rgba_2x2.png", error) && error.code == ResourceErrorCode::InvalidSound
        && tone.frameCount() == preserved, "Non-WAV file accepted or resource overwritten.");
    writeFile(assets.root() / "empty.wav", {});
    require(!tone.load(assets, "empty.wav", error) && error.code == ResourceErrorCode::InvalidSound
        && tone.frameCount() == preserved, "Empty file accepted or resource overwritten.");
    std::filesystem::remove(assets.root() / "empty.wav");

    ResourceLimits limits;
    limits.fileBytes = 59;
    require(!tone.load(assets, "pcm_s16_stereo.wav", error, limits) && error.code == ResourceErrorCode::LimitExceeded,
        "File size limit ignored.");
    limits = {};
    limits.decoderBytes = 4 * 2 * sizeof(float) - 1;
    require(!tone.load(assets, "pcm_s16_stereo.wav", error, limits) && error.code == ResourceErrorCode::LimitExceeded,
        "Decoded size limit ignored.");
}

void checkOffline()
{
    ResourceError error;
    const SoundFiles generated;
    SoundResource tone;
    check(tone.load(generated.files, "mono_22050.wav", error), error);

    AudioSystem system;
    AudioDeviceInfo info;
    require(!system.available() && !system.deviceInfo(info), "A stopped system reports a device.");
    require(system.masterVolume() == 1.0F, "A new system is not at full volume.");
    SoundInstance instance;
    require(!system.createInstance(tone, instance, error) && error.code == ResourceErrorCode::InvalidState,
        "A stopped system created an instance.");
    instance.play();
    instance.restart();
    instance.pause();
    instance.resume();
    instance.stop();
    instance.setLooping(true);
    instance.setVolume(0.5F);
    require(!instance.isPlaying() && !instance.isPaused() && !instance.isLooping() && instance.volume() == 0.0F
        && instance.positionInFrames() == 0, "An empty instance reports state.");
    system.setMasterVolume(0.5F);
    require(system.masterVolume() == 0.5F, "Master volume of a stopped system was not kept.");
    system.shutdown();
}

int checkDevice()
{
    ResourceError error;
    AudioSystem system;
    system.setMasterVolume(0.5F);
    if (!system.start(error)) {
        std::cout << "Skipped: " << error.message << '\n';
        return 77;
    }
    require(system.available(), "A started system is not available.");
    check(system.start(error), error);
    AudioDeviceInfo info;
    require(system.deviceInfo(info) && !info.backend.empty() && info.sampleRate > 0 && info.channelCount > 0,
        "The device reports no backend or format.");
    std::cout << "Audio backend: " << info.backend << ", " << info.sampleRate << " Hz, "
        << info.channelCount << " channels\n";
    require(system.masterVolume() == 0.5F, "Master volume set before the start was not applied.");
    system.setMasterVolume(0.25F);
    require(system.masterVolume() == 0.25F, "Master volume was not applied.");
    system.shutdown();
    require(!system.available() && !system.deviceInfo(info), "A stopped system reports a device.");
    require(system.masterVolume() == 0.25F, "Master volume was lost on shutdown.");
    system.shutdown();
    check(system.start(error), error);
    require(system.available() && system.masterVolume() == 0.25F, "The system did not start again.");
    return 0;
}

int checkPlayback()
{
    ResourceError error;
    const SoundFiles generated;
    SoundResource mono;
    SoundResource stereo;
    check(mono.load(generated.files, "mono_22050.wav", error), error);
    check(stereo.load(generated.files, "stereo_48000.wav", error), error);

    AudioSystem system;
    if (!system.start(error)) {
        std::cout << "Skipped: " << error.message << '\n';
        return 77;
    }
    system.setMasterVolume(0.5F);

    SoundInstance first;
    SoundInstance second;
    SoundInstance other;
    check(system.createInstance(mono, first, error), error);
    check(system.createInstance(mono, second, error), error);
    check(system.createInstance(stereo, other, error), error);
    require(!first.isPlaying() && !first.isPaused() && !first.isLooping() && first.volume() == 1.0F
        && first.positionInFrames() == 0, "A new instance is not idle.");

    // Один ресурс одновременно воспроизводится независимыми экземплярами.
    first.play();
    second.play();
    other.play();
    require(first.isPlaying() && second.isPlaying() && other.isPlaying(), "Instances did not start.");
    require(waitFor([&first] { return first.positionInFrames() > 0; })
        && waitFor([&second] { return second.positionInFrames() > 0; })
        && waitFor([&other] { return other.positionInFrames() > 0; }),
        "Playing instances do not advance.");
    require(advancesAtRate(first, 22050) && advancesAtRate(other, 48000),
        "Playback rate does not match the sound sample rate.");

    // Пауза сохраняет позицию и не влияет на другие экземпляры.
    first.restart();
    second.restart();
    require(waitFor([&first] { return first.positionInFrames() > 0; }), "A restarted instance does not advance.");
    first.pause();
    require(first.isPaused() && !first.isPlaying(), "Pause did not stop the instance.");
    const std::uint64_t pausedAt = first.positionInFrames();
    const std::uint64_t secondAt = second.positionInFrames();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    require(first.positionInFrames() == pausedAt, "A paused instance kept playing.");
    require(second.isPlaying() && second.positionInFrames() > secondAt, "Pausing one instance stopped another.");
    first.pause();
    require(first.isPaused() && first.positionInFrames() == pausedAt, "A repeated pause changed the instance.");
    first.resume();
    require(!first.isPaused() && first.isPlaying() && first.positionInFrames() >= pausedAt,
        "Resume did not continue the instance from the pause position.");
    require(waitFor([&first, pausedAt] { return first.positionInFrames() > pausedAt; }),
        "A resumed instance does not advance.");
    first.resume();
    require(first.isPlaying() && !first.isPaused(), "A repeated resume changed the instance.");

    // Перезапуск возвращает звук в начало.
    const std::uint64_t beforeRestart = first.positionInFrames();
    first.restart();
    require(first.isPlaying() && first.positionInFrames() < beforeRestart, "Restart did not rewind the instance.");

    // Остановка возвращает звук в начало; пауза и продолжение после неё не действуют.
    first.stop();
    require(!first.isPlaying() && !first.isPaused() && first.positionInFrames() == 0, "Stop did not reset the instance.");
    first.resume();
    require(!first.isPlaying(), "Resume started a stopped instance.");
    first.pause();
    require(!first.isPlaying() && !first.isPaused(), "Pause changed a stopped instance.");
    first.play();
    require(first.isPlaying() && waitFor([&first] { return first.positionInFrames() > 0; }),
        "An instance started after stop does not advance.");

    first.setVolume(0.25F);
    second.setVolume(0.75F);
    require(first.volume() == 0.25F && second.volume() == 0.75F, "Instance volume was not applied.");
    first.setLooping(true);
    require(first.isLooping() && !second.isLooping(), "Looping was not applied per instance.");

    // Короткий звук без повтора заканчивается, с повтором — играет дальше.
    ResourceFiles assets;
    check(assets.initialize(error), error);
    SoundResource shortSound;
    check(shortSound.load(assets, "pcm_s16_stereo.wav", error), error);
    SoundInstance once;
    SoundInstance forever;
    check(system.createInstance(shortSound, once, error), error);
    check(system.createInstance(shortSound, forever, error), error);
    forever.setLooping(true);
    once.play();
    forever.play();
    require(waitFor([&once] { return !once.isPlaying(); }), "A short sound did not finish.");
    require(forever.isPlaying() && forever.positionInFrames() <= shortSound.frameCount(),
        "A looping sound did not wrap around.");
    once.play();
    require(once.isPlaying(), "A finished sound did not start again.");

    // Перемещение передаёт экземпляр, а замена уничтожает прежний на лету.
    second.play();
    SoundInstance moved = std::move(second);
    require(!second.isPlaying() && moved.isPlaying(), "Move did not transfer the instance.");
    SoundInstance assigned;
    assigned = std::move(moved);
    require(!moved.isPlaying() && assigned.isPlaying(), "Move assignment did not transfer the instance.");
    SoundInstance replaced;
    check(system.createInstance(mono, replaced, error), error);
    replaced.play();
    require(waitFor([&replaced] { return replaced.positionInFrames() > 0; }), "A replaced instance does not advance.");
    check(system.createInstance(stereo, replaced, error), error);
    require(!replaced.isPlaying() && replaced.positionInFrames() == 0 && replaced.volume() == 1.0F,
        "A replaced instance kept the state of the previous one.");
    replaced.setVolume(0.5F);
    SoundResource unloaded;
    require(!system.createInstance(unloaded, replaced, error) && error.code == ResourceErrorCode::InvalidState
        && replaced.volume() == 0.5F, "An unloaded resource was accepted or the instance changed.");

    // Экземпляр хранит данные ресурса, пока звучит.
    SoundInstance orphan;
    {
        SoundResource temporary;
        check(temporary.load(generated.files, "mono_22050.wav", error), error);
        check(system.createInstance(temporary, orphan, error), error);
    }
    orphan.play();
    require(orphan.isPlaying() && waitFor([&orphan] { return orphan.positionInFrames() > 0; }),
        "An instance lost the data of its resource.");

    // Остановка системы: прежние экземпляры ничего не делают, новые работают.
    system.shutdown();
    require(!system.available(), "A stopped system is available.");
    require(!first.isPlaying() && !first.isPaused(), "An instance of a stopped system reports state.");
    first.play();
    first.restart();
    first.pause();
    first.resume();
    first.stop();
    first.setLooping(false);
    first.setVolume(0.1F);
    require(!first.isPlaying() && !first.isPaused() && !first.isLooping() && first.volume() == 0.0F
        && first.positionInFrames() == 0, "An instance of a stopped system still acts.");
    check(system.start(error), error);
    SoundInstance fresh;
    check(system.createInstance(mono, fresh, error), error);
    fresh.play();
    require(fresh.isPlaying() && waitFor([&fresh] { return fresh.positionInFrames() > 0; }),
        "The system did not start again.");
    first.play();
    require(!first.isPlaying(), "An instance of the previous device started playing.");

    // Система может быть уничтожена раньше своего экземпляра.
    SoundInstance late;
    {
        AudioSystem temporary;
        check(temporary.start(error), error);
        check(temporary.createInstance(mono, late, error), error);
        late.play();
        require(late.isPlaying(), "An instance of a temporary system did not start.");
    }
    late.play();
    require(!late.isPlaying(), "An instance outliving its system still acts.");
    return 0;
}
}

int main(int argumentCount, char* arguments[])
{
    if (argumentCount != 2) {
        std::cerr << "Usage: audio_test <resources|offline|device|playback>\n";
        return 1;
    }
    const std::string scenario = arguments[1];
    try {
        if (scenario == "resources") {
            checkResources();
            return 0;
        }
        if (scenario == "offline") {
            checkOffline();
            return 0;
        }
        if (scenario == "device") {
            return checkDevice();
        }
        if (scenario == "playback") {
            return checkPlayback();
        }
        std::cerr << "Unknown scenario: " << scenario << '\n';
        return 1;
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
