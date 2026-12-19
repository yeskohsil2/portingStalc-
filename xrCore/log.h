#ifndef logH
#define logH

#define VPUSH(a) a.x, a.y, a.z

#ifdef XR_PORTABLE_CORE
#include "_types.h"
#include <cstdio>
// Caller owns the stream and must detach it before closing.
void xrSetLogStream(std::FILE* stream);
using LogCallback = void (*)(LPCSTR);
void SetLogCB(LogCallback cb);
void Msg(LPCSTR format, ...) __attribute__((format(printf, 1, 2)));
void Log(LPCSTR msg);
void Log(LPCSTR msg, LPCSTR value);
void Log(LPCSTR msg, u32 value);
void Log(LPCSTR msg, int value);
void Log(LPCSTR msg, float value);
bool xrLastLogSucceeded();
int xrLastLineResult();
#else
void XRCORE_API __cdecl Msg(LPCSTR format, ...);
void XRCORE_API Log(LPCSTR msg);
void XRCORE_API Log(LPCSTR msg);
void XRCORE_API Log(LPCSTR msg, LPCSTR dop);
void XRCORE_API Log(LPCSTR msg, u32 dop);
void XRCORE_API Log(LPCSTR msg, int dop);
void XRCORE_API Log(LPCSTR msg, float dop);
void XRCORE_API Log(LPCSTR msg, const Fvector& dop);
void XRCORE_API Log(LPCSTR msg, const Fmatrix& dop);
void XRCORE_API LogWinErr(LPCSTR msg, long err_code);

typedef void (*LogCallback)(LPCSTR string);
void XRCORE_API SetLogCB(LogCallback cb);
void CreateLog(BOOL no_log = FALSE);
void InitLog();
void CloseLog();
void XRCORE_API FlushLog();

extern XRCORE_API xr_vector<shared_str>* LogFile;
extern XRCORE_API BOOL LogExecCB;
#endif

#endif
