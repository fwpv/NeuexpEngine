#pragma once

// Тестовая копия audio.cpp создаёт движок без аудиоустройства, чтобы проверять
// только время жизни звуковых узлов и не зависеть от звукового оборудования.
#define ma_engine_init neuexp_audio_lifetime_engine_init
