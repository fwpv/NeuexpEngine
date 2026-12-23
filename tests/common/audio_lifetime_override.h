#pragma once

// Тестовая копия audio.cpp создаёт движок без аудиоустройства, чтобы проверять
// только время жизни звуковых узлов и не зависеть от звукового оборудования.
// Ресурсный менеджер без рабочих потоков избавляет счётчик от фоновых аллокаций.
#define ma_engine_init neuexp_audio_lifetime_engine_init
#define ma_engine_uninit neuexp_audio_lifetime_engine_uninit
