#pragma once

// Подмена двух функций miniaudio для проверки отказов. Заголовок включается
// принудительно перед audio.cpp, поэтому вызовы модуля уходят в заглушки теста
// audio_errors_test.cpp, а объявления в miniaudio.h переименовываются вместе с ними.
#define ma_engine_init neuexp_audio_test_engine_init
#define ma_sound_init_from_data_source neuexp_audio_test_sound_init
