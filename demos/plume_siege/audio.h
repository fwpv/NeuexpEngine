#pragma once

#include "audio/audio.h"
#include "core/resources.h"
#include "sound.h"

#include <array>

namespace PlumeSiege
{
// Звуковые эффекты через звуковую подсистему движка. При отсутствии
// аудиоустройства демо продолжает работать без звука.
class Audio
{
public:
    bool load(const NeuexpEngine::ResourceFiles& files, NeuexpEngine::ResourceError& error);
    void play(Sound sound);
    // Общая громкость: выключенный звук сразу заглушает играющие эффекты.
    void setEnabled(bool enabled);
    void shutdown();

private:
    // Экземпляры не владеют ресурсами и системой, поэтому объявлены последними:
    // при уничтожении они освобождаются первыми.
    NeuexpEngine::AudioSystem system;
    std::array<NeuexpEngine::SoundResource, SoundCount> resources;
    std::array<NeuexpEngine::SoundInstance, SoundCount> instances;
};
}
