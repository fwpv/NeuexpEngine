#pragma once

#include "audio/audio.h"
#include "core/resources.h"

#include <array>

namespace Vitrage
{
enum class SoundId
{
    Paddle,
    BlockHit,
    BlockBreak,
    Explode,
    Laser,
    Drop,
    PowerUp,
    BallLost,
    Shield,
    LevelClear,
    LevelFail,
    Victory,
    UiClick,
    Count
};

constexpr int SoundCount = static_cast<int>(SoundId::Count);

// При отсутствии аудиоустройства демо продолжает работать без звука.
class Audio
{
public:
    bool load(const NeuexpEngine::ResourceFiles& files, NeuexpEngine::ResourceError& error);
    void setVolume(int percent);
    void play(SoundId sound);
    // Освобождает доигравшие одноразовые экземпляры; вызывается раз в кадр.
    void update();
    void shutdown();

private:
    NeuexpEngine::AudioSystem system;
    std::array<NeuexpEngine::SoundResource, SoundCount> resources;
    float volume = 0.8F;
};
}
