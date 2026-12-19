#pragma once
#include "_types.h"
#include <atomic>
#include <functional>
#include <utility>

using str_c = const char*;

struct str_value {
    std::atomic<u32> dwReference{1};
    const u32 dwLength;
    const u32 dwCRC;
    const char* const value;

    str_value(str_c text, u32 length, u32 crc);
    ~str_value();
};

class shared_str {
    str_value* p_ = nullptr;
    void _dec() noexcept;
public:
    shared_str() = default;
    shared_str(str_c text);
    shared_str(const shared_str& other) noexcept : p_(other.p_)
    {
        if (p_)
            p_->dwReference.fetch_add(1, std::memory_order_relaxed);
    }
    shared_str(shared_str&& other) noexcept : p_(std::exchange(other.p_, nullptr)) {}
    ~shared_str() { _dec(); }
    shared_str& operator=(shared_str other) noexcept { swap(other); return *this; }
    shared_str& operator=(str_c text) { shared_str(text).swap(*this); return *this; }
    void _set(str_c text) { *this = text; }
    void _set(const shared_str& other) { *this = other; }
    const str_value* _get() const { return p_; }
    str_c c_str() const { return p_ ? p_->value : nullptr; }
    str_c operator*() const { return c_str(); }
    bool operator!() const { return !p_; }
    u32 size() const { return p_ ? p_->dwLength : 0; }
    char operator[](std::size_t index) const { return index < size() ? p_->value[index] : 0; }
    void swap(shared_str& other) noexcept { std::swap(p_, other.p_); }
    bool equal(const shared_str& other) const { return p_ == other.p_; }
    shared_str& sprintf(const char* format, ...) __attribute__((format(printf, 2, 3)));
};

inline bool operator==(const shared_str& a, const shared_str& b) { return a.equal(b); }
inline bool operator!=(const shared_str& a, const shared_str& b) { return !a.equal(b); }
inline bool operator<(const shared_str& a, const shared_str& b)
{
    return std::less<const str_value*>{}(a._get(), b._get());
}
inline bool operator>(const shared_str& a, const shared_str& b) { return b < a; }
inline void swap(shared_str& a, shared_str& b) noexcept { a.swap(b); }
inline u32 xr_strlen(const shared_str& text) { return text.size(); }
