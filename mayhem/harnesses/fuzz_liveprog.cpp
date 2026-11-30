/* Liveprog (.eel) script import: JamesDspWrapper.setLiveprog -> LiveProgStringParser -> the EEL2
 * compiler/VM (@init runs at load, @sample per frame during processFloat). Input = script text. */
#include "wrapper_common.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  JNIEnv *env = fj_env();
  jlong self = wrapper_alloc(env);
  jstring id = fj_string("fuzz.eel");
  jstring script = fj_string_n((const char *)data, size);
  Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setLiveprog(env, fj_dummy(), self, JNI_TRUE, id, script);
  wrapper_process(env, self, 2, 128);
  wrapper_free(env, self);
  return 0;
}
