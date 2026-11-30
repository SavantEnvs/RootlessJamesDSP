/* See fakejni.h. Only the JNIEnv entries RootlessJamesDSP's native code calls are filled in;
 * any other entry is NULL, so an unexpected call crashes loudly instead of misbehaving. */
#include "fakejni.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct fj_obj {
  jsize len;
  size_t elsize;
  void *data;
  struct fj_obj *next;
} fj_obj;

static fj_obj *g_live = NULL;
static fj_obj g_dummy;

static fj_obj *fj_new(jsize len, size_t elsize, size_t extra) {
  fj_obj *o = (fj_obj *)calloc(1, sizeof(fj_obj));
  if (!o) abort();
  o->len = len;
  o->elsize = elsize;
  o->data = calloc((size_t)len * elsize + extra ? (size_t)len * elsize + extra : 1, 1);
  if (!o->data) abort();
  o->next = g_live;
  g_live = o;
  return o;
}

jstring fj_string_n(const char *s, size_t n) {
  fj_obj *o = fj_new((jsize)n, 1, 1);
  if (n) memcpy(o->data, s, n);
  return (jstring)o;
}
jstring fj_string(const char *s) { return fj_string_n(s, strlen(s)); }
jarray fj_array(const void *data, jsize len, size_t elsize) {
  fj_obj *o = fj_new(len, elsize, 0);
  if (data && len) memcpy(o->data, data, (size_t)len * elsize);
  return (jarray)o;
}
void *fj_data(jobject o) { return o ? ((fj_obj *)o)->data : NULL; }
jsize fj_len(jobject o) { return o ? ((fj_obj *)o)->len : 0; }
jobject fj_dummy(void) { return (jobject)&g_dummy; }

void fj_reset(void) {
  while (g_live) {
    fj_obj *n = g_live->next;
    free(g_live->data);
    free(g_live);
    g_live = n;
  }
}

/* Method IDs: a fixed table keyed by (name, signature); read-only once created. */
typedef struct { char name[64]; char sig[96]; } fj_method;
static fj_method g_methods[32];
static int g_nmethods = 0;
static int g_last_int = 0;
static int g_vdc_errors = 0;
int fj_last_int_arg(void) { return g_last_int; }
int fj_vdc_error_count(void) { return g_vdc_errors; }

static jmethodID GetMethodID(JNIEnv *env, jclass c, const char *name, const char *sig) {
  (void)env; (void)c;
  for (int i = 0; i < g_nmethods; i++)
    if (!strcmp(g_methods[i].name, name) && !strcmp(g_methods[i].sig, sig))
      return (jmethodID)&g_methods[i];
  if (g_nmethods == 32) abort();
  fj_method *m = &g_methods[g_nmethods++];
  snprintf(m->name, sizeof m->name, "%s", name);
  snprintf(m->sig, sizeof m->sig, "%s", sig);
  return (jmethodID)m;
}

static void record_call(jmethodID mid, va_list ap) {
  fj_method *m = (fj_method *)mid;
  if (!m) abort(); /* a JVM would crash on a NULL method id */
  if (!strncmp(m->sig, "(I", 2)) g_last_int = va_arg(ap, int);
  if (!strcmp(m->name, "onVdcParseError")) g_vdc_errors++;
}
static void CallVoidMethod(JNIEnv *env, jobject o, jmethodID mid, ...) {
  (void)env; (void)o;
  va_list ap; va_start(ap, mid); record_call(mid, ap); va_end(ap);
}
static void CallVoidMethodV(JNIEnv *env, jobject o, jmethodID mid, va_list ap) {
  (void)env; (void)o; record_call(mid, ap);
}
static jboolean CallBooleanMethod(JNIEnv *env, jobject o, jmethodID mid, ...) {
  (void)env; (void)o; (void)mid; return JNI_TRUE;
}

static jclass FindClass(JNIEnv *env, const char *n) { (void)env; (void)n; return (jclass)&g_dummy; }
static jclass GetObjectClass(JNIEnv *env, jobject o) { (void)env; (void)o; return (jclass)&g_dummy; }
static jobject NewGlobalRef(JNIEnv *env, jobject o) { (void)env; return o; }
static void DeleteGlobalRef(JNIEnv *env, jobject o) { (void)env; (void)o; }
static void DeleteLocalRef(JNIEnv *env, jobject o) { (void)env; (void)o; /* freed by fj_reset */ }
static jobject NewObject(JNIEnv *env, jclass c, jmethodID m, ...) { (void)env; (void)c; (void)m; return fj_array(NULL, 0, 1); }
static jboolean ExceptionCheck(JNIEnv *env) { (void)env; return JNI_FALSE; }

static const char *GetStringUTFChars(JNIEnv *env, jstring s, jboolean *isCopy) {
  (void)env; if (isCopy) *isCopy = JNI_FALSE; return (const char *)fj_data(s);
}
static void ReleaseStringUTFChars(JNIEnv *env, jstring s, const char *c) { (void)env; (void)s; (void)c; }
static jsize GetStringUTFLength(JNIEnv *env, jstring s) { (void)env; return (jsize)strlen((const char *)fj_data(s)); }
static jstring NewStringUTF(JNIEnv *env, const char *s) { (void)env; return s ? fj_string(s) : NULL; }
static jsize GetArrayLength(JNIEnv *env, jarray a) { (void)env; return fj_len(a); }

/* Get/Release<Type>ArrayElements, one correctly typed pair per element type (UBSan's -fsanitize=function
 * rejects calls through a cast function pointer). */
#define FJ_ELEMS(Name, JType, JArr)                                                     \
  static JType *Get##Name##ArrayElements(JNIEnv *e, JArr a, jboolean *isCopy) {        \
    (void)e; if (isCopy) *isCopy = JNI_FALSE; return (JType *)fj_data(a);              \
  }                                                                                     \
  static void Release##Name##ArrayElements(JNIEnv *e, JArr a, JType *p, jint mode) {   \
    (void)e; (void)a; (void)p; (void)mode;                                              \
  }
FJ_ELEMS(Int, jint, jintArray)
FJ_ELEMS(Float, jfloat, jfloatArray)
FJ_ELEMS(Double, jdouble, jdoubleArray)
FJ_ELEMS(Short, jshort, jshortArray)
FJ_ELEMS(Boolean, jboolean, jbooleanArray)

/* Set<Type>ArrayRegion: a JVM throws ArrayIndexOutOfBoundsException (the app dies) on a bad range. */
static void set_region(jarray a, jsize start, jsize len, const void *buf) {
  fj_obj *o = (fj_obj *)a;
  if (!o || start < 0 || len < 0 || start > o->len || len > o->len - start) {
    fprintf(stderr, "fakejni: Set*ArrayRegion out of bounds (start=%d len=%d array=%d)\n",
            (int)start, (int)len, o ? (int)o->len : -1);
    abort();
  }
  if (len) memmove((char *)o->data + (size_t)start * o->elsize, buf, (size_t)len * o->elsize);
}
static void SetIntArrayRegion(JNIEnv *e, jintArray a, jsize s, jsize l, const jint *b) { (void)e; set_region(a, s, l, b); }
static void SetFloatArrayRegion(JNIEnv *e, jfloatArray a, jsize s, jsize l, const jfloat *b) { (void)e; set_region(a, s, l, b); }
static void SetDoubleArrayRegion(JNIEnv *e, jdoubleArray a, jsize s, jsize l, const jdouble *b) { (void)e; set_region(a, s, l, b); }
static jfloatArray NewFloatArray(JNIEnv *e, jsize l) { (void)e; if (l < 0) abort(); return (jfloatArray)fj_array(NULL, l, sizeof(jfloat)); }
static jintArray NewIntArray(JNIEnv *e, jsize l) { (void)e; if (l < 0) abort(); return (jintArray)fj_array(NULL, l, sizeof(jint)); }
static jbooleanArray NewBooleanArray(JNIEnv *e, jsize l) { (void)e; if (l < 0) abort(); return (jbooleanArray)fj_array(NULL, l, sizeof(jboolean)); }

static struct JNINativeInterface_ g_table;
static const struct JNINativeInterface_ *g_envp = NULL;

JNIEnv *fj_env(void) {
  if (!g_envp) {
    memset(&g_table, 0, sizeof g_table);
    g_table.FindClass = FindClass;
    g_table.GetObjectClass = GetObjectClass;
    g_table.NewGlobalRef = NewGlobalRef;
    g_table.DeleteGlobalRef = DeleteGlobalRef;
    g_table.DeleteLocalRef = DeleteLocalRef;
    g_table.NewObject = NewObject;
    g_table.ExceptionCheck = ExceptionCheck;
    g_table.GetMethodID = GetMethodID;
    g_table.CallVoidMethod = CallVoidMethod;
    g_table.CallVoidMethodV = CallVoidMethodV;
    g_table.CallBooleanMethod = CallBooleanMethod;
    g_table.GetStringUTFChars = GetStringUTFChars;
    g_table.ReleaseStringUTFChars = ReleaseStringUTFChars;
    g_table.GetStringUTFLength = GetStringUTFLength;
    g_table.NewStringUTF = NewStringUTF;
    g_table.GetArrayLength = GetArrayLength;
    g_table.GetIntArrayElements = GetIntArrayElements;
    g_table.GetFloatArrayElements = GetFloatArrayElements;
    g_table.GetDoubleArrayElements = GetDoubleArrayElements;
    g_table.GetShortArrayElements = GetShortArrayElements;
    g_table.GetBooleanArrayElements = GetBooleanArrayElements;
    g_table.ReleaseIntArrayElements = ReleaseIntArrayElements;
    g_table.ReleaseFloatArrayElements = ReleaseFloatArrayElements;
    g_table.ReleaseDoubleArrayElements = ReleaseDoubleArrayElements;
    g_table.ReleaseShortArrayElements = ReleaseShortArrayElements;
    g_table.ReleaseBooleanArrayElements = ReleaseBooleanArrayElements;
    g_table.SetIntArrayRegion = SetIntArrayRegion;
    g_table.SetFloatArrayRegion = SetFloatArrayRegion;
    g_table.SetDoubleArrayRegion = SetDoubleArrayRegion;
    g_table.NewFloatArray = NewFloatArray;
    g_table.NewIntArray = NewIntArray;
    g_table.NewBooleanArray = NewBooleanArray;
    g_envp = &g_table;
  }
  return (JNIEnv *)&g_envp;
}
