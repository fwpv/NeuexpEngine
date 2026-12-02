#pragma once

#include "core/resources.h"
#include "sound.h"

#include <memory>

namespace PlumeSiege
{
// Воспроизведение звуковых эффектов через miniaudio.
// При отсутствии аудиоустройства демо продолжает работать без звука.
class Audio
{
public:
    Audio();
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    bool load(const NeuexpEngine::ResourceFiles& files, NeuexpEngine::ResourceError& error);
    void play(Sound sound);
    void setEnabled(bool enabled);
    bool isEnabled() const;
    void shutdown();

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
