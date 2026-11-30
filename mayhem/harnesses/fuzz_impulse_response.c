/* Impulse-response import: JdspImpResToolbox.ReadImpulseResponseToFloat, the JNI call the app makes
 * when the user picks a convolver IR file (.wav/.irs/.flac/.mp3). Decodes with dr_wav/dr_flac/dr_mp3,
 * resamples (libsamplerate), splits channels, trims/minimum-phases (convMode 1/2) and applies the
 * "advanced waveform editing" parameters (advParam[0..5]; upstream fix 4d2741b2 validates them).
 *
 * Input layout:
 *   byte 0      file extension: 0 wav, 1 irs, 2 flac, 3 mp3 (the decoder is chosen by extension)
 *   byte 1      convMode 0..2
 *   byte 2      target sample rate: even 48000, odd 44100 (the app's two engine rates)
 *   bytes 3..26 advParam[6], little-endian int32 (the Kotlin caller always passes exactly 6)
 *   rest        the file contents, written to a scratch file under $TMPDIR */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "fakejni.h"

JNIEXPORT jfloatArray JNICALL Java_me_timschneeberger_rootlessjamesdsp_interop_JdspImpResToolbox_ReadImpulseResponseToFloat(
    JNIEnv *env, jobject obj, jstring path, jint targetSampleRate, jintArray jImpInfo, jint convMode, jintArray jadvParam);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  static const char *exts[] = {".wav", ".irs", ".flac", ".mp3"};
  if (size < 27) return -1;
  const char *ext = exts[data[0] & 3];
  jint convMode = data[1] % 3;
  jint rate = (data[2] & 1) ? 44100 : 48000;
  jint adv[6];
  memcpy(adv, data + 3, sizeof adv);

  const char *tmp = getenv("TMPDIR");
  char path[4096];
  snprintf(path, sizeof path, "%s/fuzz_ir_XXXXXX%s", (tmp && *tmp) ? tmp : "/tmp", ext);
  int fd = mkstemps(path, (int)strlen(ext));
  if (fd < 0) abort();
  const uint8_t *p = data + 27;
  size_t left = size - 27;
  while (left) {
    ssize_t w = write(fd, p, left);
    if (w <= 0) abort();
    p += w; left -= (size_t)w;
  }
  close(fd);

  JNIEnv *env = fj_env();
  jstring jpath = fj_string(path);
  jintArray info = (jintArray)fj_array(NULL, 4, sizeof(jint));
  jintArray advp = (jintArray)fj_array(adv, 6, sizeof(jint));
  Java_me_timschneeberger_rootlessjamesdsp_interop_JdspImpResToolbox_ReadImpulseResponseToFloat(
      env, fj_dummy(), jpath, rate, info, convMode, advp);
  unlink(path);
  fj_reset();
  return 0;
}
