#!/usr/bin/env bash
#
# mayhem/build.sh — build RootlessJamesDSP's native audio engine (app/src/main/cpp: the JamesDSP
# engine submodule, the impulse-response toolbox and the JNI wrapper) natively on Linux, without the
# Android NDK/Gradle, and link libFuzzer harnesses that call the exported JNI functions through a
# JVM-less JNIEnv (mayhem/harnesses/fakejni.c). Upstream's CMakeLists.txt only targets the NDK
# (shared libs + liblog), so the same source globs are compiled here directly.
#
# Outputs: /mayhem/fuzz_<t> (libFuzzer), /mayhem/fuzz_<t>-standalone (run-once reproducer), and
# mayhem/build/test/selftest_{toolbox,wrapper} (normal flags, run by mayhem/test.sh).
# All objects live under mayhem/build/ (gitignored by mayhem/.gitignore).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${JNI_HOME:=/usr/lib/jvm/default-java}"
export CC CXX

cd "$SRC"
CPP=app/src/main/cpp
JDSP=$CPP/libjamesdsp/Main/libjamesdsp/jni/jamesdsp/jdsp
TBX=$CPP/libjdspimptoolbox
WRP=$CPP/libjamesdsp-wrapper
H=mayhem/harnesses
B=mayhem/build
[ -f "$JDSP/jdsp_header.h" ] || { echo "build.sh: $JDSP missing — the libjamesdsp git submodule is not checked out" >&2; exit 1; }
[ -f "$JNI_HOME/include/jni.h" ] || { echo "build.sh: no jni.h under $JNI_HOME/include" >&2; exit 1; }

INC=(-I"$JDSP" -I"$TBX/main" -I"$CPP/libcrashlytics-connector" -I"$H/shim" -I"$H"
     -I"$JNI_HOME/include" -I"$JNI_HOME/include/linux")
CSTD=(-std=gnu11 -w -Wno-error=implicit-int -Wno-error=implicit-function-declaration -Wno-error=int-conversion -Wno-error=incompatible-pointer-types)
CXXSTD=(-std=gnu++17 -w -DNO_CRASHLYTICS -include cstring)

# Same file sets as app/src/main/cpp/CMakeLists.txt + its includes.
mapfile -t ENGINE_C < <(find "$JDSP" -name '*.c' | LC_ALL=C sort; echo "$CPP/EELStdOutExtension.c")
mapfile -t TOOLBOX_C < <(find "$TBX" -name '*.c' | LC_ALL=C sort)
mapfile -t WRAPPER_CXX < <(find "$WRP" -name '*.cpp' | LC_ALL=C sort; echo "$CPP/libcrashlytics-connector/Log.cpp")

# compile <outdir> <compiler> <flags...> -- <sources...>: one object per source (path-mangled name),
# in parallel. Always recompiles, so a re-run after a source edit is correct.
compile() {
  local out="$1" cc="$2"; shift 2
  local flags=()
  while [ "$1" != "--" ]; do flags+=("$1"); shift; done; shift
  mkdir -p "$out"
  printf '%s\n' "$@" | xargs -P "$MAYHEM_JOBS" -I{} bash -c '
    set -e; src="$1"; out="$2"; cc="$3"; shift 3
    obj="$out/$(echo "$src" | tr "/" "_").o"
    relax=""
    case "$src" in */eel2/nseel-compiler.c) relax="$relax $VM_RELAX" ;; esac
    case "$src" in */jdsp/Effects/eel2/*|*/jdsp/Effects/stereoEnhancement.c) relax="$relax $ALIGN_RELAX" ;; esac
    case "$src" in */cos_fib_paraunitary.c|*/jdsp/jdspController.c) relax="$relax $FCO_RELAX" ;; esac
    case "$src" in */jdsp/Effects/eel2/numericSys/libsamplerate/*.c)
      # -O2 and no SanitizerCoverage here (ASan/UBSan unchanged): see NOCOV in build.sh.
      set -- $(printf "%s\n" "$@" | grep -vx -- "-fsanitize=fuzzer-no-link") -O2 ;;
    esac
    $cc "$@" $relax -c "$src" -o "$obj"' _ {} "$out" "$cc" "${flags[@]}"
}
objs() { find "$1" -name '*.o' | LC_ALL=C sort; }

# build_set <name> <cflags...>: engine archive + toolbox + wrapper objects for one flag set.
build_set() {
  local name="$1"; shift
  local d="$B/$name"
  rm -rf "$d"; mkdir -p "$d"
  compile "$d/engine" "$CC" "$@" "${CSTD[@]}" "${INC[@]}" -- "${ENGINE_C[@]}"
  rm -f "$d/libjamesdsp.a"; ar rcs "$d/libjamesdsp.a" $(objs "$d/engine")
  compile "$d/toolbox" "$CC" "$@" "${TOOLBOX_RELAX[@]}" "${CSTD[@]}" "${INC[@]}" -- "${TOOLBOX_C[@]}"
  compile "$d/wrapper" "$CXX" "$@" "${CXXSTD[@]}" "${INC[@]}" -- "${WRAPPER_CXX[@]}"
}

# 1) The engine, toolbox and wrapper, sanitized. The fuzzer set also carries SanitizerCoverage
#    (-fsanitize=fuzzer-no-link) so libFuzzer sees edges in the project, not just in the harness;
#    the standalone set is the same code without it (it links no libFuzzer runtime).
# UBSan relaxations, each scoped to the source files that trip it on benign, input-independent code
# (ASan and every other UBSan check stay halting, in every file; the DDC/.vdc parser vdc.c, the
# GraphicEQ parser ArbFIRGen.c, the convolver and the whole toolbox keep alignment and
# float-cast-overflow on):
#   alignment            Effects/eel2/* (the EEL2 VM and the DSP library its builtins call) and
#                        Effects/stereoEnhancement.c. The VM allocates its char* name tables 1-byte
#                        aligned (nseel-compiler.c: newCtxDataBlock(sizeof(char *)*NSEEL_VARS_PER_BLOCK,
#                        1)); builtins such as the crossovers memcpy their state struct into the VM's
#                        float RAM and call generalFdesign.c on it there (4-byte aligned); and the stereo
#                        enhancer keeps its WarpedPFB filterbanks in char arrays inside JamesDSPLib
#                        (polyphaseFilterbank.c). The first and last run in JamesDSPInit, every input.
#   float-cast-overflow  cos_fib_paraunitary.c: JamesDSPInit -> StereoEnhancementRefresh -> subsamplingCal
#                        casts a NaN (0/0 for the last filterbank band) to unsigned, every input.
#                        jdspController.c: JamesDSPInit seeds its dither RNG from time(0) and stores
#                        (uint64_t)(randXorshift()*2.0), negative about half the time.
#   shift-base           toolbox only: dr_wav/dr_flac/dr_mp3 assemble little-endian integers as
#                        (data[3] << 24), which UBSan reports for any header byte >= 0x80.
# In nseel-compiler.c (which #includes glue_port.h) three more checks are relaxed because the VM
# trips them by design on every script, valid ones included:
#   array-bounds     GLUE_CALL_CODE starts its float stack pointer at fpstack-1
#   function         builtins (e.g. _eel_iirBandSplitterInit) are called through a generic pointer type
#   pointer-overflow the code-size pass offsets a NULL output buffer (bufOut + parm_size)
TOOLBOX_RELAX=() VM_RELAX="" ALIGN_RELAX="" FCO_RELAX=""
case "$SANITIZER_FLAGS" in *undefined*)
  TOOLBOX_RELAX=(-fno-sanitize=shift-base)
  VM_RELAX="-fno-sanitize=array-bounds,function,pointer-overflow"
  ALIGN_RELAX="-fno-sanitize=alignment"
  FCO_RELAX="-fno-sanitize=float-cast-overflow" ;;
esac
export VM_RELAX ALIGN_RELAX FCO_RELAX
# NOCOV: the engine's own libsamplerate copy (jdsp/Effects/eel2/numericSys/libsamplerate) is built
# without -fsanitize=fuzzer-no-link (still ASan+UBSan). JamesDSPInit -> JamesDSPRefreshBlob resamples
# the built-in HRTF/impulse blobs through its sinc converter on every engine allocation; with
# SanitizerCoverage's per-comparison callbacks in that inner loop, init cost ~0.8 s per input and the
# wrapper targets ran at ~1 exec/s. The resampler is third-party DSP, not a parser of fuzzed data.
FUZZ_FLAGS=(-O1 $SANITIZER_FLAGS $DEBUG_FLAGS)
build_set fuzz "${FUZZ_FLAGS[@]}" -fsanitize=fuzzer-no-link
build_set standalone "${FUZZ_FLAGS[@]}"

$CC "${FUZZ_FLAGS[@]}" -c mayhem/lsan_off.cc -o "$B/lsan_off.o"
$CC "${FUZZ_FLAGS[@]}" -c "$STANDALONE_FUZZ_MAIN" -o "$B/standalone_main.o"
for set in fuzz standalone; do
  extra=(); [ "$set" = fuzz ] && extra=(-fsanitize=fuzzer-no-link)
  # fakejni.c is compiled once as C (for the C toolbox) and once as C++ (for the C++ wrapper): <jni.h>
  # gives JNIEnv a different type in each, and UBSan's -fsanitize=function checks the callee's type.
  $CC "${FUZZ_FLAGS[@]}" "${extra[@]}" "${CSTD[@]}" "${INC[@]}" -c $H/fakejni.c -o "$B/$set/fakejni_c.o"
  $CXX "${FUZZ_FLAGS[@]}" "${extra[@]}" "${CXXSTD[@]}" "${INC[@]}" -x c++ -c $H/fakejni.c -o "$B/$set/fakejni_cxx.o"
  $CC "${FUZZ_FLAGS[@]}" "${extra[@]}" "${CSTD[@]}" "${INC[@]}" -c $H/fuzz_impulse_response.c -o "$B/$set/fuzz_impulse_response.o"
  for t in liveprog vdc graphiceq convolver; do
    $CXX "${FUZZ_FLAGS[@]}" "${extra[@]}" "${CXXSTD[@]}" "${INC[@]}" -c $H/fuzz_$t.cpp -o "$B/$set/fuzz_$t.o"
  done
done

# 2) Link. The toolbox ships its own libsamplerate copy, like the engine does: in the app they are
#    separate shared libraries, so the toolbox targets link the toolbox objects BEFORE the engine
#    archive, with --allow-multiple-definition: the toolbox also re-defines a few engine helpers
#    (LLIntegerLog2, channel_splitFloat, ...), and the first (toolbox) definition wins, as symbol
#    lookup from inside libjdspimprestoolbox.so resolves them in the app.
link() { # link <set> <out> <c|cxx> <objs...>
  local set="$1" out="$2" lang="$3"; shift 3
  local drv=() ld="$CC"
  if [ "$lang" = cxx ]; then ld="$CXX"; fi
  if [ "$set" = fuzz ]; then drv=($LIB_FUZZING_ENGINE); else drv=("$B/standalone_main.o"); fi
  if [ "$lang" = c ]; then drv+=(-Wl,--allow-multiple-definition); fi
  $ld "${FUZZ_FLAGS[@]}" "${drv[@]}" "$@" "$B/$set/fakejni_$lang.o" "$B/lsan_off.o" \
      "$B/$set/libjamesdsp.a" -lm -lpthread -o "$out"
}
for set in fuzz standalone; do
  sfx=""; [ "$set" = standalone ] && sfx="-standalone"
  link $set "/mayhem/fuzz_impulse_response$sfx" c "$B/$set/fuzz_impulse_response.o" $(objs "$B/$set/toolbox")
  for t in liveprog vdc graphiceq convolver; do
    link $set "/mayhem/fuzz_$t$sfx" cxx "$B/$set/fuzz_$t.o" $(objs "$B/$set/wrapper")
  done
done

# 3) The functional self-test, with normal flags (no sanitizers): known-answer checks through the
#    same JNI entry points (mayhem/harnesses/selftest_*.c*), run by mayhem/test.sh.
T="$B/test"
TOOLBOX_RELAX=() VM_RELAX="" ALIGN_RELAX="" FCO_RELAX=""
build_set test -O2 $COVERAGE_FLAGS
$CC -O2 $COVERAGE_FLAGS "${CSTD[@]}" "${INC[@]}" -c $H/fakejni.c -o "$T/fakejni_c.o"
$CXX -O2 $COVERAGE_FLAGS "${CXXSTD[@]}" "${INC[@]}" -x c++ -c $H/fakejni.c -o "$T/fakejni_cxx.o"
$CC -O2 $COVERAGE_FLAGS "${CSTD[@]}" "${INC[@]}" -Wl,--allow-multiple-definition $H/selftest_toolbox.c "$T/fakejni_c.o" $(objs "$T/toolbox") \
    "$T/libjamesdsp.a" -lm -lpthread -o "$T/selftest_toolbox"
$CXX -O2 $COVERAGE_FLAGS "${CXXSTD[@]}" "${INC[@]}" $H/selftest_wrapper.cpp "$T/fakejni_cxx.o" $(objs "$T/wrapper") \
    "$T/libjamesdsp.a" -lm -lpthread -o "$T/selftest_wrapper"
echo "build.sh: done"
