/* ViPER DDC (.vdc) file import: JamesDspWrapper.setVdc -> DDCStringParser + DDCEnable (vdc.c), then
 * the DDC biquad cascade during processFloat. Input = .vdc file text. */
#include "wrapper_common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  JNIEnv *env = fj_env();
  jlong self = wrapper_alloc(env);
  jstring vdc = fj_string_n((const char *)data, size);
  Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setVdc(env, fj_dummy(), self, JNI_TRUE, vdc);
  wrapper_process(env, self, 2, 128);
  wrapper_free(env, self);
  return 0;
}
