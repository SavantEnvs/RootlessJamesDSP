/* Known-answer checks for JdspImpResToolbox.ReadImpulseResponseToFloat (the IR import path).
 * Prints "PASS <name>" / "FAIL <name>" per check; mayhem/test.sh counts them. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "fakejni.h"

JNIEXPORT jfloatArray JNICALL Java_me_timschneeberger_rootlessjamesdsp_interop_JdspImpResToolbox_ReadImpulseResponseToFloat(
    JNIEnv *env, jobject obj, jstring path, jint targetSampleRate, jintArray jImpInfo, jint convMode, jintArray jadvParam);

static int failures = 0;
static void check(int ok, const char *name) { printf("%s %s\n", ok ? "PASS" : "FAIL", name); if (!ok) failures++; }

static void put32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc((v >> 8) & 255, f); fputc((v >> 16) & 255, f); fputc(v >> 24, f); }
static void put16(FILE *f, uint16_t v) { fputc(v & 255, f); fputc(v >> 8, f); }
/* 16-bit PCM WAV, `ch` channels, 48 kHz, frames*ch interleaved samples. */
static void write_wav(const char *path, const int16_t *s, int frames, int ch) {
  FILE *f = fopen(path, "wb");
  if (!f) { perror(path); exit(2); }
  uint32_t bytes = (uint32_t)(frames * ch * 2);
  fwrite("RIFF", 1, 4, f); put32(f, 36 + bytes); fwrite("WAVEfmt ", 1, 8, f);
  put32(f, 16); put16(f, 1); put16(f, (uint16_t)ch); put32(f, 48000); put32(f, 48000u * ch * 2);
  put16(f, (uint16_t)(ch * 2)); put16(f, 16); fwrite("data", 1, 4, f); put32(f, bytes);
  for (int i = 0; i < frames * ch; i++) put16(f, (uint16_t)s[i]);
  fclose(f);
}

static float *load(const char *path, jint mode, const jint adv[6], jint info[4], jsize *n) {
  JNIEnv *env = fj_env();
  jintArray ji = (jintArray)fj_array(NULL, 4, sizeof(jint));
  jintArray ja = (jintArray)fj_array(adv, 6, sizeof(jint));
  jfloatArray out = Java_me_timschneeberger_rootlessjamesdsp_interop_JdspImpResToolbox_ReadImpulseResponseToFloat(
      env, fj_dummy(), fj_string(path), 48000, ji, mode, ja);
  memcpy(info, fj_data(ji), 4 * sizeof(jint));
  *n = out ? fj_len(out) : -1;
  return out ? (float *)fj_data(out) : NULL;
}

int main(void) {
  setvbuf(stdout, NULL, _IONBF, 0);
  char path[] = "/tmp/selftest_ir_XXXXXX.wav";
  int fd = mkstemps(path, 4);
  if (fd < 0) { perror("mkstemps"); return 2; }
  close(fd);

  int16_t mono[16];
  for (int i = 0; i < 16; i++) mono[i] = (int16_t)((i - 8) * 1024);
  write_wav(path, mono, 16, 1);

  jint info[4]; jsize n; float *o;
  const jint plain[6] = {-80, -100, 0, 0, 0, 0};
  o = load(path, 0, plain, info, &n);
  check(o && info[0] == 1 && info[1] == 16 && info[3] == 1 && n == 16, "mono_wav_header");
  int same = o != NULL;
  for (int i = 0; o && i < 16; i++) same &= o[i] == (float)((i - 8) * 1024) / 32768.0f;
  check(same, "mono_wav_samples");
  fj_reset();

  const jint shifted[6] = {-80, -100, 5, 0, 0, 0};
  o = load(path, 0, shifted, info, &n);
  int zeroed = o && info[3] == 1 && n == 16;
  for (int i = 0; zeroed && i < 4; i++) zeroed &= o[i] == 0.0f;
  check(zeroed, "adv_shift_zeroes_head");
  fj_reset();

  const jint bad[6] = {-80, -100, 1000, 0, 0, 0}; /* offset beyond the IR: rejected and reset */
  o = load(path, 0, bad, info, &n);
  same = o && info[3] == 0 && n == 16;
  for (int i = 0; same && i < 16; i++) same &= o[i] == (float)((i - 8) * 1024) / 32768.0f;
  check(same, "adv_invalid_reset");
  fj_reset();

  int16_t st[2 * 32];
  for (int i = 0; i < 32; i++) { st[2 * i] = (int16_t)(i * 512); st[2 * i + 1] = (int16_t)(-i * 256); }
  write_wav(path, st, 32, 2);
  o = load(path, 0, plain, info, &n);
  check(o && info[0] == 2 && info[1] == 32 && n == 64 && o[2 * 31] == 31 * 512 / 32768.0f &&
        o[2 * 31 + 1] == -31 * 256 / 32768.0f, "stereo_wav_interleave");
  fj_reset();

  unlink(path);
  return failures ? 1 : 0;
}
