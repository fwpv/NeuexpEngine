#pragma once

#include <cstddef>

// Учёт памяти miniaudio для проверки времени жизни звуковых узлов.
namespace AudioLifetimeTest
{
void* allocate(std::size_t size);
void* reallocate(void* memory, std::size_t size);
void deallocate(void* memory);

std::size_t allocationCount();
std::size_t allocationBytes();
}
