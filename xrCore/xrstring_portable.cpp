#include "xrstring.h"
#include "xrMemory.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <new>
#include <stdexcept>
#include <unordered_map>
#include <tuple>

u32 crc32(const void*, u32);

namespace {
struct Pool {
    std::mutex mutex;
    std::unordered_multimap<u32, str_value> strings;
};

Pool& pool()
{
    static Pool instance;
    return instance;
}
}

str_value::str_value(str_c text, u32 length, u32 crc)
    : dwLength(length), dwCRC(crc), value(xr_strdup(text))
{
    if (!value)
        throw std::bad_alloc();
}

str_value::~str_value()
{
    Memory.mem_free(const_cast<char*>(value));
}

shared_str::shared_str(str_c text)
{
    if (!text)
        return;
    const auto n = std::strlen(text);
    if (n > UINT32_MAX)
        throw std::length_error("shared_str exceeds u32");
    const auto length = static_cast<u32>(n);
    const u32 hash = crc32(text, length);
    auto& db = pool();
    std::lock_guard<std::mutex> lock(db.mutex);
    const auto range = db.strings.equal_range(hash);
    for (auto it = range.first; it != range.second; ++it) {
        auto& entry = it->second;
        if (entry.dwLength == length && std::memcmp(entry.value, text, n) == 0) {
            entry.dwReference.fetch_add(1, std::memory_order_relaxed);
            p_ = &entry;
            return;
        }
    }
    auto it = db.strings.emplace(std::piecewise_construct, std::forward_as_tuple(hash),
                                 std::forward_as_tuple(text, length, hash));
    p_ = &it->second;
}

void shared_str::_dec() noexcept
{
    if (!p_)
        return;
    auto& db = pool();
    std::lock_guard<std::mutex> lock(db.mutex);
    if (p_->dwReference.fetch_sub(1) != 1)
        return;
    const auto range = db.strings.equal_range(p_->dwCRC);
    for (auto it = range.first; it != range.second; ++it) {
        if (&it->second == p_) {
            db.strings.erase(it);
            return;
        }
    }
}

shared_str& shared_str::sprintf(const char* format, ...)
{
    if (!format)
        return *this;
    string4096 buffer;
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (n > 0 && static_cast<std::size_t>(n) < sizeof(buffer))
        _set(buffer);
    return *this;
}
