#include "audio_lifetime_hooks.h"

#define MA_MALLOC(sz) AudioLifetimeTest::allocate(sz)
#define MA_REALLOC(memory, sz) AudioLifetimeTest::reallocate((memory), (sz))
#define MA_FREE(memory) AudioLifetimeTest::deallocate(memory)
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>
