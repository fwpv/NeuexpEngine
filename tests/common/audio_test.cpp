#include "audio/audio.h"
#include "core/resources.h"

#include <chrono>
#include <cmath>
#include <cstddef>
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

// Подготовленные звуки для проверки воспроизведения: 440 Гц моно и 660 Гц стерео, по одной секунде.
constexpr char LowTone[] = "tone_22050_mono.wav";
constexpr char HighTone[] = "tone_44100_stereo.wav";
// Четыре кадра: проверка окончания звука.
constexpr char ShortSound[] = "pcm_s16_stereo.wav";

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

void loadSound(const char* file, SoundResource& result)
{
    ResourceError error;
    ResourceFiles assets;
    check(assets.initialize(error), error);
    check(result.load(assets, file, error), error);
}

// Открывает устройство воспроизведения; false — устройство недоступно.
// Тесты не должны звучать: общая громкость сразу ставится в ноль. Сигнал проходит
// весь путь до устройства, но на выходе тишина.
bool startSystem(AudioSystem& system)
{
    ResourceError error;
    if (!system.start(error)) {
        std::cout << "Skipped: " << error.message << '\n';
        return false;
    }
    system.setMasterVolume(0.0F);
    require(system.masterVolume() == 0.0F, "The test system is not silent.");
    return true;
}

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

// Зацикленный звук в окне измерения может перейти через начало.
bool advancesAtRate(const SoundInstance& instance, std::uint32_t sampleRate, std::uint64_t frameCount)
{
    const auto begin = std::chrono::steady_clock::now();
    const std::uint64_t start = instance.positionInFrames();
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    const std::uint64_t end = instance.positionInFrames();
    const double advanced = static_cast<double>(end >= start ? end - start : frameCount - start + end);
    return advanced > seconds * sampleRate * 0.5 && advanced < seconds * sampleRate * 1.5;
}

// Пустой и неактивный экземпляр ничего не делает ни при каких операциях.
void exercise(SoundInstance& instance)
{
    instance.play();
    instance.restart();
    instance.pause();
    instance.resume();
    instance.stop();
    instance.setLooping(true);
    instance.setVolume(0.5F);
}

bool inert(const SoundInstance& instance)
{
    return !instance.isPlaying() && !instance.isPaused() && !instance.isLooping() && instance.volume() == 0.0F
        && instance.positionInFrames() == 0;
}

void writeFile(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes)
{
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    require(output.good(), "Cannot write the test file.");
}

std::vector<std::uint8_t> pcm16Wav(std::uint16_t channelCount)
{
    constexpr std::uint32_t sampleRate = 48000;
    constexpr std::uint16_t bitsPerSample = 16;
    constexpr std::uint32_t frameCount = 4;
    const std::uint32_t blockAlign = static_cast<std::uint32_t>(channelCount) * bitsPerSample / 8;
    const std::uint32_t dataSize = frameCount * blockAlign;
    std::vector<std::uint8_t> bytes(44 + dataSize, 0);
    const auto put16 = [&bytes](std::size_t offset, std::uint16_t value) {
        bytes[offset] = static_cast<std::uint8_t>(value);
        bytes[offset + 1] = static_cast<std::uint8_t>(value >> 8);
    };
    const auto put32 = [&bytes](std::size_t offset, std::uint32_t value) {
        bytes[offset] = static_cast<std::uint8_t>(value);
        bytes[offset + 1] = static_cast<std::uint8_t>(value >> 8);
        bytes[offset + 2] = static_cast<std::uint8_t>(value >> 16);
        bytes[offset + 3] = static_cast<std::uint8_t>(value >> 24);
    };
    const auto putText = [&bytes](std::size_t offset, const char* text) {
        for (std::size_t i = 0; i < 4; ++i) {
            bytes[offset + i] = static_cast<std::uint8_t>(text[i]);
        }
    };

    putText(0, "RIFF");
    put32(4, 36 + dataSize);
    putText(8, "WAVE");
    putText(12, "fmt ");
    put32(16, 16);
    put16(20, 1);
    put16(22, channelCount);
    put32(24, sampleRate);
    put32(28, sampleRate * blockAlign);
    put16(32, static_cast<std::uint16_t>(blockAlign));
    put16(34, bitsPerSample);
    putText(36, "data");
    put32(40, dataSize);
    return bytes;
}

float maxAmplitude(const std::vector<float>& samples)
{
    float amplitude = 0.0F;
    for (const float sample : samples) {
        amplitude = std::fmax(amplitude, std::fabs(sample));
    }
    return amplitude;
}

void checkResources()
{
    ResourceError error;
    ResourceFiles assets;
    SoundResource sound;
    require(!sound.loaded() && sound.sampleRate() == 0 && sound.channelCount() == 0 && sound.frameCount() == 0
        && !sound.data(), "An empty resource reports sound data.");
    require(!sound.load(assets, ShortSound, error) && error.code == ResourceErrorCode::InvalidState,
        "Uninitialized file system accepted a sound.");
    check(assets.initialize(error), error);

    check(sound.load(assets, ShortSound, error), error);
    require(sound.loaded() && sound.sampleRate() == 48000 && sound.channelCount() == 2 && sound.frameCount() == 4
        && sound.data()->samples.size() == 8, "PCM WAV format or length differs from the file.");
    const SoundResource copy = sound;
    require(copy.data() == sound.data(), "A copy of the resource does not share its data.");

    SoundResource low;
    SoundResource high;
    check(low.load(assets, LowTone, error), error);
    require(low.sampleRate() == 22050 && low.channelCount() == 1 && low.frameCount() == 22050,
        "Mono WAV format or length differs from the file.");
    const float lowAmplitude = maxAmplitude(low.data()->samples);
    require(lowAmplitude > 0.49F && lowAmplitude < 0.51F, "Mono WAV samples were not decoded to floating point values.");
    check(high.load(assets, HighTone, error), error);
    require(high.sampleRate() == 44100 && high.channelCount() == 2 && high.frameCount() == 44100,
        "Stereo WAV format or length differs from the file.");
    const float highAmplitude = maxAmplitude(high.data()->samples);
    require(highAmplitude > 0.39F && highAmplitude < 0.41F, "Stereo WAV samples were not decoded to floating point values.");

    check(low.load(assets, HighTone, error), error);
    require(low.sampleRate() == 44100 && low.channelCount() == 2 && low.frameCount() == 44100,
        "Reload did not replace the sound data.");
    require(!low.load(assets, "missing.wav", error) && error.code == ResourceErrorCode::Io
        && low.frameCount() == 44100, "Missing file accepted or resource overwritten.");

    SoundResource failed;
    require(!failed.load(assets, "truncated.wav", error) && error.code == ResourceErrorCode::InvalidSound
        && !failed.loaded(), "Truncated WAV accepted.");
    require(!failed.load(assets, "rgba_2x2.png", error) && error.code == ResourceErrorCode::InvalidSound
        && !failed.loaded(), "Non-WAV file accepted.");
    writeFile(assets.root() / "empty.wav", {});
    require(!failed.load(assets, "empty.wav", error) && error.code == ResourceErrorCode::InvalidSound
        && !failed.loaded(), "Empty file accepted.");
    std::filesystem::remove(assets.root() / "empty.wav");

    SoundResource wide;
    writeFile(assets.root() / "channels_254.wav", pcm16Wav(254));
    check(wide.load(assets, "channels_254.wav", error), error);
    require(wide.channelCount() == 254 && wide.frameCount() == 4, "WAV at the channel limit was not decoded.");
    std::filesystem::remove(assets.root() / "channels_254.wav");
    writeFile(assets.root() / "channels_255.wav", pcm16Wav(255));
    require(!failed.load(assets, "channels_255.wav", error) && error.code == ResourceErrorCode::InvalidSound
        && !failed.loaded(), "WAV with 255 channels was accepted.");
    std::filesystem::remove(assets.root() / "channels_255.wav");
    writeFile(assets.root() / "channels_256.wav", pcm16Wav(256));
    require(!failed.load(assets, "channels_256.wav", error) && error.code == ResourceErrorCode::InvalidSound
        && !failed.loaded(), "WAV with 256 channels was accepted.");
    std::filesystem::remove(assets.root() / "channels_256.wav");

    ResourceLimits limits;
    limits.fileBytes = 59;
    require(!failed.load(assets, ShortSound, error, limits) && error.code == ResourceErrorCode::LimitExceeded,
        "File size limit ignored.");
    limits = {};
    limits.decoderBytes = 4 * 2 * sizeof(float) - 1;
    require(!failed.load(assets, ShortSound, error, limits) && error.code == ResourceErrorCode::LimitExceeded,
        "Decoded size limit ignored.");
}

void checkOffline()
{
    ResourceError error;
    SoundResource low;
    loadSound(LowTone, low);

    AudioSystem system;
    AudioDeviceInfo info;
    require(!system.available() && !system.deviceInfo(info), "A stopped system reports a device.");
    require(system.masterVolume() == 1.0F, "A new system is not at full volume.");
    SoundInstance instance;
    require(!system.createInstance(low, instance, error) && error.code == ResourceErrorCode::InvalidState,
        "A stopped system created an instance.");
    require(!system.play(low, error) && error.code == ResourceErrorCode::InvalidState,
        "A stopped system played a sound.");
    require(system.update() == 0, "A stopped system released one-shot sounds.");
    exercise(instance);
    require(inert(instance), "An empty instance reports state.");
    system.setMasterVolume(0.5F);
    require(system.masterVolume() == 0.5F, "Master volume of a stopped system was not kept.");
    system.shutdown();
}

int checkDevice()
{
    ResourceError error;
    AudioSystem system;
    if (!startSystem(system)) {
        return 77;
    }
    require(system.available(), "A started system is not available.");
    check(system.start(error), error);
    AudioDeviceInfo info;
    require(system.deviceInfo(info) && !info.backend.empty() && info.sampleRate > 0 && info.channelCount > 0,
        "The device reports no backend or format.");
    std::cout << "Audio backend: " << info.backend << ", " << info.sampleRate << " Hz, "
        << info.channelCount << " channels\n";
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
    AudioSystem system;
    if (!startSystem(system)) {
        return 77;
    }
    SoundResource low;
    SoundResource high;
    loadSound(LowTone, low);
    loadSound(HighTone, high);
    SoundInstance lowTone;
    SoundInstance highTone;
    check(system.createInstance(low, lowTone, error), error);
    check(system.createInstance(high, highTone, error), error);

    lowTone.setLooping(true);
    highTone.setLooping(true);
    lowTone.play();
    highTone.play();
    require(lowTone.isPlaying() && highTone.isPlaying(), "Instances did not start.");
    // Устройство может начать выдавать звук с задержкой, поэтому измерение
    // начинается после первого продвижения.
    require(waitFor([&lowTone, &highTone] {
        return lowTone.positionInFrames() > 0 && highTone.positionInFrames() > 0;
    }), "Instances did not start playing.");
    require(advancesAtRate(lowTone, 22050, low.frameCount())
        && advancesAtRate(highTone, 44100, high.frameCount()),
        "Playback rate does not match the sound sample rate.");
    lowTone.setLooping(false);
    highTone.setLooping(false);

    lowTone.restart();
    highTone.restart();
    lowTone.setVolume(0.25F);
    highTone.setVolume(0.5F);
    require(lowTone.volume() == 0.25F && highTone.volume() == 0.5F, "Volume was not applied.");
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    lowTone.setVolume(1.0F);
    highTone.setVolume(1.0F);

    lowTone.restart();
    highTone.restart();
    require(waitFor([&lowTone] { return lowTone.positionInFrames() > 0; }), "A restarted sound does not advance.");
    lowTone.setLooping(true);
    highTone.setLooping(true);
    lowTone.pause();
    require(lowTone.isPaused() && !lowTone.isPlaying(), "Pause did not stop the sound.");
    const std::uint64_t pausedAt = lowTone.positionInFrames();
    const std::uint64_t highAt = highTone.positionInFrames();
    require(waitFor([&highTone, highAt] { return highTone.positionInFrames() != highAt; }),
        "Pausing one sound stopped another.");
    require(lowTone.positionInFrames() == pausedAt, "A paused sound kept playing.");
    require(highTone.isPlaying(), "Pausing one sound stopped another.");

    lowTone.resume();
    require(!lowTone.isPaused() && lowTone.isPlaying() && lowTone.positionInFrames() >= pausedAt,
        "Resume did not continue the sound from the pause position.");
    require(waitFor([&lowTone, pausedAt] { return lowTone.positionInFrames() > pausedAt; }),
        "A resumed sound does not advance.");

    lowTone.setLooping(false);
    highTone.setLooping(false);
    lowTone.stop();
    highTone.stop();
    require(!lowTone.isPlaying() && !highTone.isPlaying() && lowTone.positionInFrames() == 0
        && highTone.positionInFrames() == 0, "Stop did not reset the sounds.");

    lowTone.setLooping(true);
    lowTone.play();
    std::this_thread::sleep_for(std::chrono::milliseconds(1300));
    require(lowTone.isPlaying() && lowTone.isLooping() && lowTone.positionInFrames() <= low.frameCount(),
        "A looping sound did not wrap around.");
    lowTone.stop();
    return 0;
}

void checkIndependence(SoundInstance& first, SoundInstance& second)
{
    require(!first.isPlaying() && !first.isPaused() && !first.isLooping() && first.volume() == 1.0F
        && first.positionInFrames() == 0, "A new instance is not idle.");
    first.setLooping(true);
    second.setLooping(true);
    first.play();
    second.play();
    require(waitFor([&first, &second] { return first.positionInFrames() > 0 && second.positionInFrames() > 0; }),
        "Instances of one resource do not advance.");
    first.pause();
    const std::uint64_t firstAt = first.positionInFrames();
    const std::uint64_t secondAt = second.positionInFrames();
    require(waitFor([&second, secondAt] { return second.positionInFrames() != secondAt; }),
        "Pausing one instance stopped another.");
    require(first.isPaused() && first.positionInFrames() == firstAt, "A paused instance kept playing.");
    require(second.isPlaying(), "Pausing one instance stopped another.");
    first.setLooping(false);
    second.setLooping(false);
    first.stop();
    second.stop();
}

// Пауза и продолжение меняют состояние только по цепочке Playing → Paused → Playing.
void checkPauseAndResume(SoundInstance& instance)
{
    instance.resume();
    require(!instance.isPlaying(), "Resume started a stopped instance.");
    instance.pause();
    require(!instance.isPlaying() && !instance.isPaused(), "Pause changed a stopped instance.");
    instance.play();
    require(instance.isPlaying(), "Play did not start the instance.");
    instance.pause();
    require(instance.isPaused() && !instance.isPlaying(), "Pause did not stop the instance.");
    instance.pause();
    require(instance.isPaused(), "A repeated pause changed the instance.");
    instance.resume();
    require(instance.isPlaying() && !instance.isPaused(), "Resume did not continue the instance.");
    instance.resume();
    require(instance.isPlaying() && !instance.isPaused(), "A repeated resume changed the instance.");
    instance.stop();
    require(!instance.isPlaying() && !instance.isPaused() && instance.positionInFrames() == 0,
        "Stop did not reset the instance.");
}

void checkRestart(SoundInstance& instance)
{
    instance.play();
    require(waitFor([&instance] { return instance.positionInFrames() > 1000; }), "A playing instance does not advance.");
    const std::uint64_t played = instance.positionInFrames();
    instance.restart();
    require(instance.isPlaying() && instance.positionInFrames() < played, "Restart did not rewind the instance.");
    instance.stop();
    instance.play();
    require(instance.isPlaying() && instance.positionInFrames() < 1000, "Play after stop did not start from the beginning.");
    instance.stop();
}

void checkEndAndLoop(AudioSystem& system, const SoundResource& shortSound)
{
    ResourceError error;
    SoundInstance once;
    SoundInstance forever;
    check(system.createInstance(shortSound, once, error), error);
    check(system.createInstance(shortSound, forever, error), error);
    forever.setLooping(true);
    once.play();
    forever.play();
    require(once.isPlaying() && forever.isPlaying(), "Short sounds did not start.");
    require(waitFor([&once] { return !once.isPlaying(); }), "A short sound did not finish.");
    require(forever.isPlaying() && forever.positionInFrames() <= shortSound.frameCount(),
        "A looping sound did not wrap around.");
    once.play();
    require(once.isPlaying(), "A finished sound did not start again.");
}

void checkMoveAndReplace(AudioSystem& system, const SoundResource& low, const SoundResource& high)
{
    ResourceError error;
    SoundInstance playing;
    check(system.createInstance(low, playing, error), error);
    playing.play();
    SoundInstance moved = std::move(playing);
    require(!playing.isPlaying() && moved.isPlaying(), "Move did not transfer the instance.");
    SoundInstance assigned;
    assigned = std::move(moved);
    require(!moved.isPlaying() && assigned.isPlaying(), "Move assignment did not transfer the instance.");

    check(system.createInstance(low, assigned, error), error);
    assigned.play();
    require(waitFor([&assigned] { return assigned.positionInFrames() > 0; }), "A replaced instance does not advance.");
    check(system.createInstance(high, assigned, error), error);
    require(!assigned.isPlaying() && assigned.positionInFrames() == 0 && assigned.volume() == 1.0F,
        "A replaced instance kept the state of the previous one.");

    assigned.setVolume(0.5F);
    SoundResource unloaded;
    require(!system.createInstance(unloaded, assigned, error) && error.code == ResourceErrorCode::InvalidState
        && assigned.volume() == 0.5F, "An unloaded resource was accepted or the instance changed.");
}

// Одноразовые звуки освобождаются по окончании, играющие остаются.
void checkOneShots(AudioSystem& system, const SoundResource& low, const SoundResource& shortSound)
{
    ResourceError error;
    SoundResource unloaded;
    require(!system.play(unloaded, error) && error.code == ResourceErrorCode::InvalidState,
        "An unloaded resource was played.");
    check(system.play(shortSound, error), error);
    check(system.play(shortSound, error, 0.5F), error);
    std::size_t released = 0;
    require(waitFor([&system, &released] { released += system.update(); return released == 2; }),
        "One-shot sounds were not released.");
    require(system.update() == 0, "Released one-shot sounds were counted again.");

    check(system.play(low, error), error);
    require(system.update() == 0, "A playing one-shot sound was released.");
    require(waitFor([&system] { return system.update() == 1; }), "A one-shot sound did not finish.");
}

void checkShutdownAndRestart(AudioSystem& system, const SoundResource& low)
{
    ResourceError error;
    SoundInstance before;
    check(system.createInstance(low, before, error), error);
    before.play();
    require(before.isPlaying(), "An instance did not start.");
    check(system.play(low, error), error);

    system.shutdown();
    require(!system.available() && !before.isPlaying() && !before.isPaused(),
        "An instance of a stopped system reports state.");
    exercise(before);
    require(inert(before), "An instance of a stopped system still acts.");
    require(!system.play(low, error) && error.code == ResourceErrorCode::InvalidState,
        "A stopped system played a sound.");

    check(system.start(error), error);
    require(system.update() == 0, "A one-shot sound of the previous run was released again.");
    SoundInstance after;
    check(system.createInstance(low, after, error), error);
    after.play();
    require(after.isPlaying() && waitFor([&after] { return after.positionInFrames() > 0; }),
        "The system did not start again.");
    before.play();
    require(!before.isPlaying(), "An instance of the previous run started playing.");
    after.stop();
}

int checkInstances()
{
    ResourceError error;
    AudioSystem system;
    if (!startSystem(system)) {
        return 77;
    }
    SoundResource low;
    SoundResource high;
    SoundResource shortSound;
    loadSound(LowTone, low);
    loadSound(HighTone, high);
    loadSound(ShortSound, shortSound);

    SoundInstance first;
    SoundInstance second;
    check(system.createInstance(low, first, error), error);
    check(system.createInstance(low, second, error), error);
    checkIndependence(first, second);
    checkPauseAndResume(first);
    checkRestart(second);
    checkEndAndLoop(system, shortSound);
    checkMoveAndReplace(system, low, high);
    checkOneShots(system, low, shortSound);

    // Экземпляр хранит данные ресурса, пока звучит.
    SoundInstance orphan;
    {
        SoundResource temporary;
        loadSound(LowTone, temporary);
        check(system.createInstance(temporary, orphan, error), error);
    }
    orphan.play();
    require(orphan.isPlaying() && waitFor([&orphan] { return orphan.positionInFrames() > 0; }),
        "An instance lost the data of its resource.");

    checkShutdownAndRestart(system, low);

    // Систему можно уничтожить раньше её экземпляра.
    SoundInstance late;
    {
        AudioSystem temporary;
        require(startSystem(temporary), "The temporary system did not start.");
        check(temporary.createInstance(low, late, error), error);
        late.play();
        require(late.isPlaying(), "An instance of a temporary system did not start.");
    }
    exercise(late);
    require(inert(late), "An instance outliving its system still acts.");
    return 0;
}
}

int main(int argumentCount, char* arguments[])
{
    if (argumentCount != 2) {
        std::cerr << "Usage: audio_test <resources|offline|device|playback|instances>\n";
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
        if (scenario == "instances") {
            return checkInstances();
        }
        std::cerr << "Unknown scenario: " << scenario << '\n';
        return 1;
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
