/* Host stand-in for the Android NDK <android/log.h>: the fuzz/test builds run on Linux, where
 * there is no logcat. Log calls are dropped so the fuzzer's output stays quiet. */
#ifndef MAYHEM_SHIM_ANDROID_LOG_H
#define MAYHEM_SHIM_ANDROID_LOG_H
#ifdef __cplusplus
extern "C" {
#endif
enum { ANDROID_LOG_UNKNOWN = 0, ANDROID_LOG_DEFAULT, ANDROID_LOG_VERBOSE, ANDROID_LOG_DEBUG,
       ANDROID_LOG_INFO, ANDROID_LOG_WARN, ANDROID_LOG_ERROR, ANDROID_LOG_FATAL, ANDROID_LOG_SILENT };
static inline int __android_log_print(int prio, const char *tag, const char *fmt, ...)
{ (void)prio; (void)tag; (void)fmt; return 0; }
#ifdef __cplusplus
}
#endif
#endif
