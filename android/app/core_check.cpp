#include <cfloat>
#include <cstddef>
#include "../../xrCore/_types.h"

static_assert(sizeof(s8) == 1 && sizeof(u8) == 1);
static_assert(sizeof(s16) == 2 && sizeof(u16) == 2);
static_assert(sizeof(s32) == 4 && sizeof(u32) == 4);
static_assert(sizeof(s64) == 8 && sizeof(u64) == 8);
static_assert(sizeof(f32) == 4 && sizeof(f64) == 8);
static_assert(sizeof(BOOL) == 4 && sizeof(string_path) == 520);
static_assert(alignof(u32) == 4 && alignof(u64) == 8);
static_assert(sizeof(std::size_t) == 8);
#ifdef __ANDROID__
#include <jni.h>
static_assert(sizeof(void*) == 8 && sizeof(long) == 8);
static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__);
#endif

u32 crc32(const void*, u32);

static bool check_crc()
{
    const unsigned char binary[] = {0, 0xff, 0x80, 1};
    return crc32("123456789", 9) == 0xcbf43926u &&
           crc32("", 0) == 0u &&
           crc32(binary, sizeof(binary)) == 0xd358432cu;
}

#include "../../xrCore/log.h"
#include <cstring>

#include <initializer_list>
#include "../../xrCore/xrMemory.h"

static bool check_memory()
{
    static_assert(alignof(std::max_align_t) >= 16);
    if (xr_malloc(0) || xr_alloc<u32>(SIZE_MAX) || xr_strdup(nullptr))
        return false;
    void* block = xr_realloc(nullptr, 257);
    if (!block)
        return false;
    bool ok = reinterpret_cast<std::uintptr_t>(block) % 16 == 0;
    Memory.mem_fill(block, 0xa5, 257);
    u8 expected[257];
    std::memset(expected, 0xa5, sizeof(expected));
    if (void* unexpected = xr_realloc(block, SIZE_MAX)) {
        xr_free(unexpected);
        return false;
    }
    for (std::size_t size : {8193u, 257u}) {
        void* resized = xr_realloc(block, size);
        if (!resized) {
            xr_free(block);
            return false;
        }
        block = resized;
        ok = ok && reinterpret_cast<std::uintptr_t>(block) % 16 == 0
             && std::memcmp(block, expected, sizeof(expected)) == 0;
        static_cast<u8*>(block)[size - 1] = 0xa5;
    }
    block = xr_realloc(block, 0);
    if (block) {
        xr_free(block);
        return false;
    }
    u8 data[10]{};
    Memory.mem_fill32(data + 1, 0x12345678u, 2);
    u32 words[2]{};
    Memory.mem_copy(words, data + 1, sizeof(words));
    ok = ok && !data[0] && !data[9] && words[0] == 0x12345678u && words[1] == words[0];
    char* copy = xr_strdup("xrCore");
    ok = ok && copy && std::strcmp(copy, "xrCore") == 0;
    xr_free(copy);
    xr_free(copy);
    return ok && !copy;
}

#include "../../xrCore/xrstring.h"

static bool check_strings() noexcept
{
    static_assert(sizeof(shared_str) == sizeof(void*));
    try {
        shared_str missing;
        shared_str empty("");
        if (!!missing || !empty || empty.size() || missing == empty)
            return false;
        shared_str text("Зона");
        shared_str copy = text;
        text = nullptr;
        if (copy != shared_str("Зона") || copy.size() != std::strlen("Зона"))
            return false;
        copy = *copy;
        shared_str a("3adc545b4ca357d1"), b("b69301f079ac27c3");
        if (a._get()->dwCRC != b._get()->dwCRC || a == b || a != shared_str(*a))
            return false;
        shared_str id;
        id.sprintf("quest_%u", 42u);
        return id == shared_str("quest_42") && id != shared_str("Quest_42");
    } catch (...) {
        return false;
    }
}

#include "../../xrCore/FTimer.h"
#include "../../xrCore/xrSyncronize.h"
#include <thread>

static bool check_sync() noexcept
{
    try {
        CTimerBase timer;
        timer.Start();
        const auto before = timer.GetElapsed_ticks();
        xrCriticalSection section;
        unsigned counter = 0;
        auto worker = [&] {
            for (unsigned i = 0; i < 512; ++i) {
                std::lock_guard<xrCriticalSection> guard(section);
                ++counter;
            }
        };
        {
            std::lock_guard<xrCriticalSection> guard(section);
            if (!section.TryEnter())
                return false;
            section.Leave();
        }
        std::thread background(worker);
        worker();
        background.join();
        return counter == 1024 && timer.GetElapsed_ticks() > before
            && timer.GetElapsed_sec() > 0;
    } catch (...) {
        return false;
    }
}

namespace {
thread_local unsigned received = 0;
thread_local bool valid = false;

void capture(const char* text)
{
    const char* expected[] = {"xrCore 0.11", "Log 100%", "ARM64"};
    valid = valid && received < 3 && std::strcmp(text, expected[received]) == 0;
    ++received;
}

int checkCoreStatus(std::FILE* file)
{
    int result = check_crc() ? 1 : 0;
    if (check_memory())
        result |= 16;
    if (check_strings())
        result |= 32;
    if (check_sync())
        result |= 64;
    received = 0;
    valid = true;
    xrSetLogStream(file);
    SetLogCB(capture);
    Log("xrCore", "0.11");
    const bool first = xrLastLogSucceeded();
    Msg("Log %d%%\nARM64", 100);
    xrSetLogStream(nullptr);
    if (first && xrLastLogSucceeded())
        result |= 2;
    SetLogCB(nullptr);
    if (valid && received == 3)
        result |= 4;
    if (file) {
        constexpr char expected[] = "xrCore 0.11\nLog 100%\nARM64\n";
        char actual[sizeof(expected)]{};
        const bool matches = !std::ferror(file) && std::fseek(file, 0, SEEK_SET) == 0
            && std::fread(actual, 1, sizeof(actual), file) == sizeof(expected) - 1
            && std::feof(file) && !std::ferror(file)
            && std::memcmp(actual, expected, sizeof(expected) - 1) == 0;
        if (std::fclose(file) == 0 && matches)
            result |= 8;
    }
    return result;
}
}

#include <cerrno>
#include <unistd.h>

#ifndef __ANDROID__
// Regression test for pipe descriptors on the host.
static int read_prefix(int fd)
{
    unsigned char data[4096];
    ssize_t n;
    do {
        n = ::read(fd, data, sizeof(data));
    } while (n < 0 && errno == EINTR);
    return n < 0 ? -errno : static_cast<int>(n);
}

#endif
#include "../../xrCore/archive_portable.h"
#include <cstdlib>
#include <fcntl.h>

// Two aliases, LZO1X payload "abcd" repeated 32 times. Table packed with LzHuf.cpp.
static bool check_archive(const char* base)
{
    u8 fixture[] = {
        0, 0, 0, 0, 12, 0, 0, 0, 21, 97, 98, 99, 100, 32, 91, 12, 0, 17, 0, 0,
        1, 0, 0, 128, 58, 0, 0, 0, 67, 0, 0, 0, 213, 99, 3, 49, 48, 97, 204, 70,
        0, 244, 230, 250, 143, 183, 195, 218, 1, 115, 232, 249, 125, 127, 31, 29,
        228, 104, 3, 41, 126, 21, 214, 203, 7, 249, 253, 190, 215, 75, 171, 211,
        183, 239, 130, 255, 238, 44, 255, 59, 174, 199, 131, 201, 98, 34
    };
    char path[1024];
    const int n = std::snprintf(path, sizeof(path), "%s.XXXXXX", base);
    if (n < 0 || static_cast<size_t>(n) >= sizeof(path)) return false;
    const int fd = mkstemp(path);
    if (fd < 0) return false;
    bool valid = unlink(path) == 0 && write(fd, fixture, sizeof(fixture)) == sizeof(fixture);
    xrdb::Catalog files;
    const auto r = xrdb::inspect(fd, &files, 3);
    const auto item = files.find("config/system.ltx");
    valid = valid && files.size() == 2 && item != files.end() && item->second.source == 3;
    if (valid) {
        const auto data = xrdb::load(fd, item->second);
        valid = data.size() == 128 && std::memcmp(data.data(), "abcd", 4) == 0;
    }
    valid = valid && r.error == xrdb::ok && r.files == 2 && r.compressed == 2 &&
            r.verified == 1 && r.system;
    fixture[9] ^= 1;
    valid = valid && pwrite(fd, fixture + 9, 1, 9) == 1 && xrdb::inspect(fd).error == xrdb::checksum;
    fixture[15] = 255;
    valid = valid && pwrite(fd, fixture + 15, 1, 15) == 1 && xrdb::inspect(fd).error == xrdb::payload;
    valid = valid && ftruncate(fd, sizeof(fixture) - 1) == 0 &&
            xrdb::inspect(fd).error == xrdb::structure;
    return close(fd) == 0 && valid;
}

#ifdef __ANDROID__
// One catalog per serial SAF worker. Java clears it in a finally block.
static thread_local xrdb::Catalog catalog;

extern "C" JNIEXPORT jint JNICALL
Java_org_xray_corecheck_GameFolder_catalogSize(JNIEnv*, jclass, jboolean clear)
{
    const jint count = static_cast<jint>(catalog.size());
    if (clear) xrdb::Catalog{}.swap(catalog);
    return count;
}

static const xrdb::Entry* lookup(JNIEnv* env, jbyteArray path)
{
    if (!path) return nullptr;
    const auto n = env->GetArrayLength(path);
    if (n < 1 || n >= 520) return nullptr;
    std::string key(n, 0);
    env->GetByteArrayRegion(path, 0, n, reinterpret_cast<jbyte*>(key.data()));
    if (env->ExceptionCheck()) return nullptr;
    const auto it = catalog.find(key);
    return it == catalog.end() ? nullptr : &it->second;
}

extern "C" JNIEXPORT jint JNICALL
Java_org_xray_corecheck_GameFolder_sourceOf(JNIEnv* env, jclass, jbyteArray path)
{
    try {
        const auto* entry = lookup(env, path);
        return entry ? entry->source : -1;
    } catch (...) { return -2; }
}

extern "C" JNIEXPORT jbyteArray JNICALL
Java_org_xray_corecheck_GameFolder_readEntry(JNIEnv* env, jclass, jint fd, jbyteArray path)
{
    try {
        const auto* entry = lookup(env, path);
        if (!entry) return nullptr;
        auto data = xrdb::load(fd, *entry);
        const auto n = static_cast<jsize>(data.size());
        auto result = env->NewByteArray(n);
        if (!result || env->ExceptionCheck()) return nullptr;
        if (n) env->SetByteArrayRegion(result, 0, n, reinterpret_cast<const jbyte*>(data.data()));
        return env->ExceptionCheck() ? nullptr : result;
    } catch (...) { return nullptr; }
}

extern "C" JNIEXPORT jboolean JNICALL
Java_org_xray_corecheck_GameFolder_copyCollision(JNIEnv* env,jclass,jint fd,jint output,jbyteArray path)
{
    try {
        const auto* entry=lookup(env,path);
        if(!entry || entry->real<36) return JNI_FALSE;
        auto data=xrdb::load(fd,*entry,56u*1024*1024);
        size_t pos=0;
        while(pos<data.size()){
            ssize_t n=write(output,data.data()+pos,data.size()-pos);
            if(n<0 && errno==EINTR)continue;
            if(n<=0)return JNI_FALSE;
            pos+=static_cast<size_t>(n);
        }
        return JNI_TRUE;
    } catch(...) { return JNI_FALSE; }
}

extern "C" JNIEXPORT jintArray JNICALL
Java_org_xray_corecheck_GameFolder_inspectArchive(JNIEnv* env, jclass, jint fd, jint source)
{
    const auto r = xrdb::inspect(fd, &catalog, source);
    const jint values[] = {r.error, r.files, r.compressed, r.verified, r.system};
    jintArray result = env->NewIntArray(5);
    if (!result || env->ExceptionCheck()) return nullptr;
    env->SetIntArrayRegion(result, 0, 5, values);
    return env->ExceptionCheck() ? nullptr : result;
}

extern "C" JNIEXPORT jint JNICALL
Java_org_xray_corecheck_MainActivity_checkCore(JNIEnv* env, jclass, jstring path)
{
    if (!path)
        return -1;
    const char* filename = env->GetStringUTFChars(path, nullptr);
    if (!filename)
        return -1;
    std::FILE* file = std::fopen(filename, "w+b");
    bool archive = false;
    try { archive = check_archive(filename); } catch (...) { archive = false; }
    env->ReleaseStringUTFChars(path, filename);
    return checkCoreStatus(file) | (archive ? 128 : 0);
}
#else
#include <atomic>
#include <string>
#include <thread>
#include <vector>

int main()
{
    if (!check_archive("/tmp/xrdb")) return 10;
    if (read_prefix(-1) != -EBADF)
        return 7;
    int ends[2];
    if (pipe(ends) != 0)
        return 8;
    const auto written = write(ends[1], "ltx", 3);
    close(ends[1]);
    const bool ok = written == 3 && read_prefix(ends[0]) == 3 && read_prefix(ends[0]) == 0;
    close(ends[0]);
    if (!ok)
        return 9;
    if (checkCoreStatus(nullptr) != 119)
        return 6;
    if (checkCoreStatus(std::tmpfile()) != 127)
        return 1;
    Log(nullptr);
    if (xrLastLogSucceeded())
        return 2;
    static std::string output;
    SetLogCB([](const char* s) { output += s; });
    const std::string longLine = std::string(2999, 'a') + "Я" + std::string(4000, 'b');
    Log(longLine.c_str());
    if (!xrLastLogSucceeded() || output != longLine)
        return 3;
    output.clear();
    Msg("%s", longLine.c_str());
    if (xrLastLogSucceeded() || output.find(" [truncated]") == std::string::npos)
        return 4;
    static std::atomic<unsigned> count{0};
    SetLogCB([](const char* s) {
        if (std::strcmp(s, "worker 42") == 0)
            ++count;
    });
    static std::atomic<bool> memoryOk{true};
    std::vector<std::thread> workers;
    for (int i = 0; i < 4; ++i)
        workers.emplace_back([] {
            for (int j = 0; j < 100; ++j) {
                if (!check_memory() || !check_strings())
                    memoryOk = false;
                Log("worker", 42);
            }
        });
    for (auto& worker : workers)
        worker.join();
    SetLogCB(nullptr);
    return memoryOk && count == 400 ? 0 : 5;
}
#endif
