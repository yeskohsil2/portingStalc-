#include "xrMemory.h"
#include <cstdlib>
#include <cstring>

xrMemory Memory;

void* xrMemory::mem_alloc(std::size_t size)
{
    if (!size || size > PTRDIFF_MAX)
        return nullptr;
    return std::malloc(size);
}

void* xrMemory::mem_realloc(void* block, std::size_t size)
{
    if (!size) {
        mem_free(block);
        return nullptr;
    }
    if (size > PTRDIFF_MAX)
        return nullptr;
    return std::realloc(block, size);
}

void xrMemory::mem_free(void* block)
{
    std::free(block);
}

void xrMemory::mem_copy(void* dest, const void* src, u32 bytes)
{
    if (bytes && dest && src)
        std::memmove(dest, src, bytes);
}

void xrMemory::mem_fill(void* dest, int value, u32 bytes)
{
    if (bytes && dest)
        std::memset(dest, value, bytes);
}

void xrMemory::mem_fill32(void* dest, u32 value, u32 count)
{
    if (!dest)
        return;
    auto* bytes = static_cast<u8*>(dest);
    for (std::size_t i = 0; i < count; ++i)
        std::memcpy(bytes + i * sizeof(value), &value, sizeof(value));
}

char* xr_strdup(const char* text)
{
    if (!text)
        return nullptr;
    const auto size = std::strlen(text) + 1;
    char* copy = xr_alloc<char>(size);
    if (copy)
        std::memcpy(copy, text, size);
    return copy;
}
