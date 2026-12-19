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

namespace {
thread_local int codes[3]{};
thread_local unsigned received = 0;
thread_local bool valid = false;

void capture(const char* text)
{
    const char* expected[] = {"xrCore 0.3.2", "Log 100%", "ARM64"};
    valid = valid && received < 3 && std::strcmp(text, expected[received]) == 0;
    if (received < 3)
        codes[received] = xrLastLineResult();
    ++received;
}

int checkCoreStatus(std::FILE* file)
{
    int result = check_crc() ? 1 : 0;
    for (int& code : codes)
        code = 0;
    received = 0;
    valid = true;
    xrSetLogStream(file);
    SetLogCB(capture);
    Log("xrCore", "0.3.2");
    Msg("Log %d%%\nARM64", 100);
    xrSetLogStream(nullptr);
    if (codes[0] > 0 && codes[1] > 0 && codes[2] > 0)
        result |= 2;
    SetLogCB(nullptr);
    if (valid && received == 3)
        result |= 4;
    if (file) {
        constexpr char expected[] = "xrCore 0.3.2\nLog 100%\nARM64\n";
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

#ifdef __ANDROID__
extern "C" JNIEXPORT jintArray JNICALL
Java_org_xray_corecheck_MainActivity_checkCore(JNIEnv* env, jclass, jstring path)
{
    if (!path)
        return nullptr;
    const char* filename = env->GetStringUTFChars(path, nullptr);
    if (!filename)
        return nullptr;
    std::FILE* file = std::fopen(filename, "w+b");
    env->ReleaseStringUTFChars(path, filename);
    const int status = checkCoreStatus(file);
    int warning = 0;
    if (!(status & 2)) {
        Log("~ xrCore INFO delivery failed, checking WARN");
        warning = xrLastLineResult();
    }
    const jint values[] = {status, codes[0], codes[1], codes[2], warning};
    jintArray report = env->NewIntArray(5);
    if (!report || env->ExceptionCheck())
        return nullptr;
    env->SetIntArrayRegion(report, 0, 5, values);
    return env->ExceptionCheck() ? nullptr : report;
}
#else
#include <atomic>
#include <string>
#include <thread>
#include <vector>

int main()
{
    if (checkCoreStatus(nullptr) != 7)
        return 6;
    if (checkCoreStatus(std::tmpfile()) != 15 || codes[0] <= 0 || codes[1] <= 0 || codes[2] <= 0)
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
    std::vector<std::thread> workers;
    for (int i = 0; i < 4; ++i)
        workers.emplace_back([] {
            for (int j = 0; j < 100; ++j)
                Log("worker", 42);
        });
    for (auto& worker : workers)
        worker.join();
    SetLogCB(nullptr);
    return count == 400 ? 0 : 5;
}
#endif
