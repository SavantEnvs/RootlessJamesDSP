/* Known-answer checks for the JamesDspWrapper JNI surface (Liveprog, DDC, GraphicEQ).
 * Prints "PASS <name>" / "FAIL <name>" per check; mayhem/test.sh counts them. */
#include <stdio.h>
#include <math.h>
#include <string>
#include "wrapper_common.h"

static int failures = 0;
static void check(bool ok, const char *name) { printf("%s %s\n", ok ? "PASS" : "FAIL", name); if (!ok) failures++; }

/* Run `blocks` blocks of 128 frames of a 1 kHz sine at amplitude 0.5; return the last block. */
static void run(JNIEnv *env, jlong self, int blocks, float *last, double *energy) {
  jfloatArray in = (jfloatArray)fj_array(NULL, 256, sizeof(jfloat));
  jfloatArray out = (jfloatArray)fj_array(NULL, 256, sizeof(jfloat));
  float *pi = (float *)fj_data(in), *po = (float *)fj_data(out);
  long t = 0;
  *energy = 0;
  for (int b = 0; b < blocks; b++) {
    for (int i = 0; i < 128; i++, t++) pi[2 * i] = pi[2 * i + 1] = 0.5f * (float)sin(2 * M_PI * 1000.0 * t / 48000.0);
    Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_processFloat(env, fj_dummy(), self, in, out, 0, -1);
    if (b >= blocks / 2) for (int i = 0; i < 256; i++) *energy += (double)po[i] * po[i];
  }
  memcpy(last, po, 256 * sizeof(float));
}

static std::string slurp(const char *path) {
  std::string s; FILE *f = fopen(path, "rb"); if (!f) return s;
  char buf[4096]; size_t n; while ((n = fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
  fclose(f); return s;
}

int main(int argc, char **argv) {
  setvbuf(stdout, NULL, _IONBF, 0);
  JNIEnv *env = fj_env();
  float last[256]; double e0, e1;

  jlong self = wrapper_alloc(env);
  run(env, self, 64, last, &e0);
  check(e0 > 1.0, "passthrough_has_signal");
  jboolean r = Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setLiveprog(env, fj_dummy(), self, JNI_TRUE,
      fj_string("t.eel"), fj_string("@init\nx = 0;\n\n@sample\nspl0 = 0.25;\nspl1 = -0.125;\n"));
  check(r && fj_last_int_arg() > 0, "liveprog_compiles");
  run(env, self, 16, last, &e1);
  bool dc = true;
  for (int i = 0; i < 128; i++) dc &= fabsf(last[2 * i] - 0.25f) < 1e-4f && fabsf(last[2 * i + 1] + 0.125f) < 1e-4f;
  check(dc, "liveprog_sets_samples");
  Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setLiveprog(env, fj_dummy(), self, JNI_TRUE,
      fj_string("t.eel"), fj_string("@init\nx = 0;\n\n@sample\nspl0 = (;\n"));
  check(fj_last_int_arg() <= 0, "liveprog_syntax_error_reported");
  wrapper_free(env, self);

  self = wrapper_alloc(env);
  r = Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setGraphicEq(env, fj_dummy(), self, JNI_TRUE,
      fj_string("GraphicEQ: 20 -40; 1000 -40; 20000 -40"));
  run(env, self, 64, last, &e1);
  check(r && e1 < e0 * 0.01 && e1 > 0, "graphiceq_attenuates_40db");
  wrapper_free(env, self);

  if (argc > 1) {
    std::string vdc = slurp(argv[1]);
    self = wrapper_alloc(env);
    int errs = fj_vdc_error_count();
    r = Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setVdc(env, fj_dummy(), self, JNI_TRUE, fj_string(vdc.c_str()));
    check(!vdc.empty() && r && fj_vdc_error_count() == errs, "vdc_file_accepted");
    run(env, self, 64, last, &e1);
    check(e1 > 0 && fabs(e1 - e0) > 1e-6 * e0, "vdc_changes_output");
    wrapper_free(env, self);
  }
  self = wrapper_alloc(env);
  int errs = fj_vdc_error_count();
  r = Java_me_timschneeberger_rootlessjamesdsp_interop_JamesDspWrapper_setVdc(env, fj_dummy(), self, JNI_TRUE, fj_string("not a vdc"));
  check(!r && fj_vdc_error_count() == errs + 1, "vdc_garbage_rejected");
  wrapper_free(env, self);
  return failures ? 1 : 0;
}
