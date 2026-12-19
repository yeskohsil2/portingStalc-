#ifndef TYPES_H
#define TYPES_H

#ifdef XR_PORTABLE_CORE
#include <cstdint>
#include <limits>
#endif

// Type defs
typedef signed char s8;
typedef unsigned char u8;

typedef signed short s16;
typedef unsigned short u16;

typedef signed int s32;
typedef unsigned int u32;

#ifdef XR_PORTABLE_CORE
using s64 = std::int64_t;
using u64 = std::uint64_t;
#else
typedef signed __int64 s64;
typedef unsigned __int64 u64;
#endif

typedef float f32;
typedef double f64;

typedef char* pstr;
typedef const char* pcstr;

// windoze stuff
#ifndef _WINDOWS_
typedef int BOOL;
typedef pstr LPSTR;
typedef pcstr LPCSTR;
#define TRUE true
#define FALSE false
#endif

// Type limits
#define type_max(T) (std::numeric_limits<T>::max())
#define type_min(T) (-std::numeric_limits<T>::max())
#define type_zero(T) (std::numeric_limits<T>::min())
#define type_epsilon(T) (std::numeric_limits<T>::epsilon())

#define int_max type_max(int)
#define int_min type_min(int)
#define int_zero type_zero(int)

#define flt_max type_max(float)
#define flt_min type_min(float)
//#define FLT_MAX         3.402823466e+38F        /* max value */
//#define FLT_MIN         1.175494351e-38F        /* min positive value */
#ifndef FLT_MAX
#define FLT_MAX flt_max
#endif
#ifndef FLT_MIN
#define FLT_MIN flt_min
#endif

#define flt_zero type_zero(float)
#define flt_eps type_epsilon(float)

#define dbl_max type_max(double)
#define dbl_min type_min(double)
#define dbl_zero type_zero(double)
#define dbl_eps type_epsilon(double)

typedef char string16[16];
typedef char string32[32];
typedef char string64[64];
typedef char string128[128];
typedef char string256[256];
typedef char string512[512];
typedef char string1024[1024];
typedef char string2048[2048];
typedef char string4096[4096];

#ifdef XR_PORTABLE_CORE
// Preserve the legacy MSVC buffer size independently of POSIX PATH_MAX.
typedef char string_path[2 * 260];
#else
typedef char string_path[2 * _MAX_PATH];
#endif

#endif
