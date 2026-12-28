#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
CSOUND_BIN="${CSOUND_BIN:-csound}"

cmake -S "$ROOT" -B "$BUILD_DIR" "$@"
cmake --build "$BUILD_DIR" --parallel

if [[ "$(uname -s)" == "Darwin" ]]; then
  PLUGIN="$BUILD_DIR/libmodule_compiler.dylib"
else
  PLUGIN="$BUILD_DIR/libmodule_compiler.so"
fi

status=0
for csd in "$ROOT"/examples/*.csd; do
  name="$(basename "$csd")"
  if out=$("$CSOUND_BIN" -n -d --opcode-lib="$PLUGIN" "$csd" 2>&1); then
    if printf '%s\n' "$out" | grep -qiE 'syntax error|error:|llvm bitcode not available|JIT module not ready|invalid handle|failed to compile'; then
      printf 'FAIL %s\n' "$name"
      printf '%s\n' "$out" | grep -iE 'syntax error|error:|llvm bitcode not available|JIT module not ready|invalid handle|failed to compile' || true
      status=1
    else
      printf 'PASS %s\n' "$name"
    fi
  else
    printf 'FAIL %s (csound exited nonzero)\n' "$name"
    printf '%s\n' "$out"
    status=1
  fi
done

run_csound() {
  if command -v timeout >/dev/null 2>&1; then
    timeout 30 "$CSOUND_BIN" -n -d --opcode-lib="$PLUGIN" "$1" 2>&1
  else
    "$CSOUND_BIN" -n -d --opcode-lib="$PLUGIN" "$1" 2>&1
  fi
}

if out=$(run_csound "$ROOT/tests/udo_compile_accept.csd"); then
  if printf '%s\n' "$out" | grep -q "udo_compile: compiled UDO 'MyGain'" &&
     ! printf '%s\n' "$out" | grep -qiE 'FAIL|syntax error|error:'; then
    printf 'PASS udo_compile_accept.csd\n'
  else
    printf 'FAIL udo_compile_accept.csd\n'
    printf '%s\n' "$out"
    status=1
  fi
else
  printf 'FAIL udo_compile_accept.csd (csound exited nonzero)\n'
  printf '%s\n' "$out"
  status=1
fi

if out=$(run_csound "$ROOT/tests/udo_compile_stage2.csd"); then
  if printf '%s\n' "$out" | grep -q "kJit=0.300000" &&
     ! printf '%s\n' "$out" | grep -qiE 'FAIL|error:'; then
    printf 'PASS udo_compile_stage2.csd\n'
  else
    printf 'FAIL udo_compile_stage2.csd\n'
    printf '%s\n' "$out"
    status=1
  fi
else
  printf 'FAIL udo_compile_stage2.csd (csound exited nonzero)\n'
  printf '%s\n' "$out"
  status=1
fi

if out=$(run_csound "$ROOT/tests/udo_compile_stage3.csd"); then
  if printf '%s\n' "$out" | grep -q "kErr1=0.000000 kErr2=0.000000 kErr3=0.000000 kErr4=0.000000 kErr5=0.000000 kErr6=0.000000 kErr7=0.000000" &&
     ! printf '%s\n' "$out" | grep -qiE 'FAIL|error:'; then
    printf 'PASS udo_compile_stage3.csd\n'
  else
    printf 'FAIL udo_compile_stage3.csd\n'
    printf '%s\n' "$out"
    status=1
  fi
else
  printf 'FAIL udo_compile_stage3.csd (csound exited nonzero)\n'
  printf '%s\n' "$out"
  status=1
fi

if out=$(run_csound "$ROOT/tests/udo_compile_stage3_bounds.csd"); then
  printf 'FAIL udo_compile_stage3_bounds.csd (expected bounds error)\n'
  status=1
elif printf '%s\n' "$out" | grep -q 'Out of range in a-vector'; then
  printf 'PASS udo_compile_stage3_bounds.csd\n'
else
  printf 'FAIL udo_compile_stage3_bounds.csd (no bounds error)\n'
  printf '%s\n' "$out"
  status=1
fi

if out=$(run_csound "$ROOT/tests/udo_compile_stage4_cf.csd"); then
  if printf '%s\n' "$out" | grep -q "kErr1=0.000000 kErr2=0.000000 kErr3=0.000000 kErr4=0.000000 kErr5=0.000000" &&
     ! printf '%s\n' "$out" | grep -qiE 'FAIL|error:'; then
    printf 'PASS udo_compile_stage4_cf.csd\n'
  else
    printf 'FAIL udo_compile_stage4_cf.csd\n'
    printf '%s\n' "$out"
    status=1
  fi
else
  printf 'FAIL udo_compile_stage4_cf.csd (csound exited nonzero)\n'
  printf '%s\n' "$out"
  status=1
fi

if out=$(run_csound "$ROOT/tests/udo_compile_delay.csd"); then
  if printf '%s\n' "$out" | grep -q "kErr=0.000000 kErr=0.000000 kErr=0.000000 kErr=0.000000 kErr=0.000000 kErr=0.000000 kErr=0.000000 kErr=0.000000 kErr=0.000000 kErr=0.000000" &&
     ! printf '%s\n' "$out" | grep -qiE 'FAIL|error:'; then
    printf 'PASS udo_compile_delay.csd\n'
  else
    printf 'FAIL udo_compile_delay.csd\n'
    printf '%s\n' "$out"
    status=1
  fi
else
  printf 'FAIL udo_compile_delay.csd (csound exited nonzero)\n'
  printf '%s\n' "$out"
  status=1
fi

shopt -s nullglob
for csd in "$ROOT"/tests/udo_compile_reject_*.csd; do
  name="$(basename "$csd")"
  if out=$(run_csound "$csd"); then
    printf 'FAIL %s (expected rejection)\n' "$name"
    status=1
  elif printf '%s\n' "$out" | grep -qi 'udo_compile:'; then
    printf 'PASS %s\n' "$name"
  else
    printf 'FAIL %s (no udo_compile error)\n' "$name"
    printf '%s\n' "$out"
    status=1
  fi
done

exit "$status"
