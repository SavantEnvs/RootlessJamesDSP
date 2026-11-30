/* GraphicEQ string (AutoEQ / "GraphicEQ: f g; f g; ..." import): JamesDspWrapper.setGraphicEq ->
 * ArbitraryResponseEqualizerStringParser + the FIR design/convolver (arbEqConv.c), then processFloat.
 * Input = the GraphicEQ string. */
#include "wrapper_common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  JNIEnv *env = fj_env();
  jlong self = wrapper_alloc(env);
  jstring eq = fj_string_n((const char *)data, size);
  Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setGraphicEq(env, fj_dummy(), self, JNI_TRUE, eq);
  wrapper_process(env, self, 2, 128);
  wrapper_free(env, self);
  return 0;
}
