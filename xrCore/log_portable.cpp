#include "log.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace {
std::recursive_mutex writeLock;
std::FILE* fileStream = nullptr;
LogCallback callback = nullptr;
thread_local bool inCallback = false;
thread_local int lineResult = 0;
thread_local bool succeeded = false;

bool emit(const char* line)
{
#ifdef __ANDROID__
    const int level = line[0] == '!' ? ANDROID_LOG_ERROR :
                      line[0] == '~' ? ANDROID_LOG_WARN : ANDROID_LOG_INFO;
    const int rc = __android_log_print(level, "xrCore", "%s", line);
    const bool ok = rc > 0;
#else
    const int rc = std::fprintf(stderr, "%s\n", line);
    const bool ok = rc >= 0;
#endif
    const bool stored = fileStream && std::fprintf(fileStream, "%s\n", line) >= 0
                        && std::fflush(fileStream) == 0;
    lineResult = rc;
    if (callback && !inCallback) {
        struct Guard {
            Guard() { inCallback = true; }
            ~Guard() { inCallback = false; }
        } guard;
        callback(line);
        lineResult = rc;
    }
    return ok || stored;
}
}

int xrLastLineResult() { return lineResult; }
bool xrLastLogSucceeded() { return succeeded; }

void xrSetLogStream(std::FILE* stream)
{
    std::lock_guard<std::recursive_mutex> lock(writeLock);
    fileStream = stream;
}

void SetLogCB(LogCallback cb)
{
    std::lock_guard<std::recursive_mutex> lock(writeLock);
    callback = cb;
}

void Log(const char* msg)
{
    succeeded = false;
    if (!msg)
        return;
    std::lock_guard<std::recursive_mutex> lock(writeLock);
    bool ok = true;
    char line[3001];
    for (;;) {
        const size_t length = std::strcspn(msg, "\n");
        size_t remaining = length;
        do {
            size_t count = std::min(remaining, sizeof(line) - 1);
            if (count < remaining) {
                while (count && (static_cast<unsigned char>(msg[count]) & 0xc0) == 0x80)
                    --count;
                if (!count)
                    count = sizeof(line) - 1;
            }
            std::memcpy(line, msg, count);
            line[count] = 0;
            ok = emit(!count && *msg == '\n' ? " " : line) && ok;
            msg += count;
            remaining -= count;
        } while (remaining);
        if (!*msg)
            break;
        ++msg;
    }
    succeeded = ok;
}

void Msg(const char* format, ...)
{
    succeeded = false;
    if (!format)
        return;
    char text[4096];
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    if (n < 0)
        return;
    if (static_cast<size_t>(n) >= sizeof(text)) {
        constexpr char suffix[] = " [truncated]";
        size_t end = sizeof(text) - sizeof(suffix);
        while (end && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80)
            --end;
        std::memcpy(text + end, suffix, sizeof(suffix));
        Log(text);
        succeeded = false;
        return;
    }
    Log(text);
}

void Log(const char* msg, const char* value)
{
    if (value && msg)
        Msg("%s %s", msg, value);
    else
        Log(msg);
}

void Log(const char* msg, u32 value) { Msg("%s %u", msg ? msg : "", value); }
void Log(const char* msg, int value) { Msg("%s %d", msg ? msg : "", value); }
void Log(const char* msg, float value) { Msg("%s %f", msg ? msg : "", value); }
