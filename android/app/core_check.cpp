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
#include <android/log.h>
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

#ifdef __ANDROID__
extern "C" JNIEXPORT jboolean JNICALL
Java_org_xray_corecheck_MainActivity_checkCore(JNIEnv*, jclass)
{
    const bool ok = check_crc();
    __android_log_print(ok ? ANDROID_LOG_INFO : ANDROID_LOG_ERROR,
                        "xrCore", "ARM64 types PASS, CRC32 %s", ok ? "PASS" : "FAIL");
    return ok ? JNI_TRUE : JNI_FALSE;
}
#else
int main()
{
    return check_crc() ? 0 : 1;
}
#endif
