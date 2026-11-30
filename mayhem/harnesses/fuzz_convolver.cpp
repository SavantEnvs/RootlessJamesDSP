/* Convolver impulse response: JamesDspWrapper.setConvolver -> Convolver1DLoadImpulseResponse
 * (convolver1D.c, 1/2/4-channel IR, FFT convolver setup), then convolution in processFloat.
 * Input: byte 0 picks irChannels (1, 2 or 4 — the only counts ReadImpulseResponseToFloat returns);
 * the rest are the IR's interleaved float samples. irFrames = samples / channels, consistent with the
 * array length, as the Kotlin caller passes them. */
#include "wrapper_common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  static const jint chans[] = {1, 2, 4, 1};
  if (size < 1) return -1;
  jint ch = chans[data[0] & 3];
  jsize nfloat = (jsize)((size - 1) / sizeof(float));
  jint frames = nfloat / ch;
  JNIEnv *env = fj_env();
  jlong self = wrapper_alloc(env);
  jfloatArray ir = (jfloatArray)fj_array(data + 1, frames * ch, sizeof(jfloat));
  Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setConvolver(env, fj_dummy(), self, JNI_TRUE, ir, ch, frames);
  wrapper_process(env, self, 2, 128);
  wrapper_free(env, self);
  return 0;
}
