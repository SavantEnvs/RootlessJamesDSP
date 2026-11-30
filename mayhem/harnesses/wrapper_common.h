/* Shared driver for the JamesDspWrapper JNI targets: allocate an engine exactly as the app does
 * (JamesDspWrapper.alloc), apply one fuzzed effect setting, push a few interleaved stereo float
 * blocks through processFloat, and free the engine. Each input gets a fresh engine, so no DSP state
 * carries across inputs. */
#ifndef MAYHEM_WRAPPER_COMMON_H
#define MAYHEM_WRAPPER_COMMON_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <jni.h>
#include "fakejni.h"

extern "C" {
JNIEXPORT jlong JNICALL Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_alloc(JNIEnv *, jobject, jobject);
JNIEXPORT void JNICALL Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_free(JNIEnv *, jobject, jlong);
JNIEXPORT void JNICALL Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_processFloat(JNIEnv *, jobject, jlong, jfloatArray, jfloatArray, jint, jint);
JNIEXPORT jboolean JNICALL Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setLiveprog(JNIEnv *, jobject, jlong, jboolean, jstring, jstring);
JNIEXPORT jboolean JNICALL Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setVdc(JNIEnv *, jobject, jlong, jboolean, jstring);
JNIEXPORT jboolean JNICALL Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setGraphicEq(JNIEnv *, jobject, jlong, jboolean, jstring);
JNIEXPORT jboolean JNICALL Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setConvolver(JNIEnv *, jobject, jlong, jboolean, jfloatArray, jint, jint);
}

static inline jlong wrapper_alloc(JNIEnv *env) {
  jlong self = Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_alloc(env, fj_dummy(), fj_dummy());
  if (self == 0 || self == 1 || self == 2) abort(); /* engine setup failed: a harness/environment bug */
  return self;
}

/* frames: stereo frames per block. The input is a fixed deterministic signal. */
static inline void wrapper_process(JNIEnv *env, jlong self, int blocks, int frames) {
  jfloatArray in = (jfloatArray)fj_array(NULL, frames * 2, sizeof(jfloat));
  jfloatArray out = (jfloatArray)fj_array(NULL, frames * 2, sizeof(jfloat));
  float *pin = (float *)fj_data(in);
  uint32_t lcg = 12345u;
  for (int b = 0; b < blocks; b++) {
    for (int i = 0; i < frames * 2; i++) {
      lcg = lcg * 1103515245u + 12345u;
      pin[i] = ((float)((lcg >> 9) & 0xffff) / 65535.0f - 0.5f) * 0.5f;
    }
    Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_processFloat(env, fj_dummy(), self, in, out, 0, -1);
  }
}

static inline void wrapper_free(JNIEnv *env, jlong self) {
  Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_free(env, fj_dummy(), self);
  fj_reset();
}
#endif
