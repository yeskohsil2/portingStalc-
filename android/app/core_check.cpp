#include <cstdint>
#ifdef __ANDROID__
#include <android/log.h>
#include <jni.h>
static_assert(sizeof(void*) == 8 && sizeof(long) == 8);
static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__);
#endif

std::uint32_t crc32(const void*, std::uint32_t);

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
                        "xrCore", "CRC32 %s", ok ? "PASS" : "FAIL");
    return ok ? JNI_TRUE : JNI_FALSE;
}
#else
int main()
{
    return check_crc() ? 0 : 1;
}
#endif
