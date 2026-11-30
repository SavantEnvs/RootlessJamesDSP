/* A JVM-less JNIEnv for driving RootlessJamesDSP's exported JNI functions from native code.
 * jstring / jarray handles point at a small {len, elsize, data} record; Get*ArrayElements hand out
 * the record's own heap buffer (exactly len elements), so ASan sees any out-of-bounds access. */
#ifndef MAYHEM_FAKEJNI_H
#define MAYHEM_FAKEJNI_H
#include <jni.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
JNIEnv *fj_env(void);
jstring fj_string(const char *s);                     /* NUL-terminated copy */
jstring fj_string_n(const char *s, size_t n);         /* copy of n bytes, NUL-terminated */
jarray fj_array(const void *data, jsize len, size_t elsize); /* copy (data may be NULL = zeroed) */
void *fj_data(jobject o);
jsize fj_len(jobject o);
/* The object every method call is made on (callback interface, class, ...). */
jobject fj_dummy(void);
/* Free every handle created since the last reset (fj_* and the env's New* calls). */
void fj_reset(void);
/* Last int argument passed to a CallVoidMethod whose signature starts with "(I" (onLiveprogResult). */
int fj_last_int_arg(void);
int fj_vdc_error_count(void);
#ifdef __cplusplus
}
#endif
#endif
