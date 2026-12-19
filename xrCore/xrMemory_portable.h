#pragma once

#include "_types.h"
#include <cstddef>
#include <limits>

class xrMemory {
public:
    void* mem_alloc(std::size_t size);
    void* mem_realloc(void* block, std::size_t size);
    void mem_free(void* block);
    void mem_copy(void* dest, const void* src, u32 bytes);
    void mem_fill(void* dest, int value, u32 bytes);
    void mem_fill32(void* dest, u32 value, u32 count);
};

extern xrMemory Memory;

inline void* xr_malloc(std::size_t size) { return Memory.mem_alloc(size); }
inline void* xr_realloc(void* block, std::size_t size) { return Memory.mem_realloc(block, size); }

template<class T>
T* xr_alloc(std::size_t count)
{
    static_assert(alignof(T) <= alignof(std::max_align_t), "Extended alignment is unsupported");
    if (count > std::numeric_limits<std::size_t>::max() / sizeof(T))
        return nullptr;
    return static_cast<T*>(xr_malloc(count * sizeof(T)));
}

template<class T>
void xr_free(T*& block)
{
    Memory.mem_free(block);
    block = nullptr;
}

char* xr_strdup(const char* text);
