#!/usr/bin/env bash
set -euo pipefail

TOOLS_DIR="$HOME/.cache/lab4_tools"
PLUGIN_INC=$(dirname "$(find "$TOOLS_DIR/root" -name "gcc-plugin.h" | head -n 1)")
PLUGIN_ROOT=$(dirname "$PLUGIN_INC")

cd "$TOOLS_DIR/aflpp"
if [ ! -f "$TOOLS_DIR/aflpp/afl-gcc-pass.so" ]; then
  make -f GNUmakefile.gcc_plugin \
    PLUGIN_DIR="$PLUGIN_ROOT" \
    CFLAGS="-I$PLUGIN_INC" \
    CXXFLAGS="-I$PLUGIN_INC" \
    all -j "$(nproc)" || true
fi

# Put /usr/bin BEFORE aflpp so real /usr/bin/as is found (avoiding afl-as symlink recursion)
export PATH="/usr/bin:/bin:$TOOLS_DIR/aflpp"
export AFL_PATH="$TOOLS_DIR/aflpp"

echo 'int main(){return 0;}' > /tmp/afl_check.cc
if "$TOOLS_DIR/aflpp/afl-g++-fast" /tmp/afl_check.cc -o /tmp/afl_check_out 2>/dev/null; then
  AFL_CXX="$TOOLS_DIR/aflpp/afl-g++-fast"
else
  "$TOOLS_DIR/aflpp/afl-g++" /tmp/afl_check.cc -o /tmp/afl_check_out
  AFL_CXX="$TOOLS_DIR/aflpp/afl-g++"
fi
rm -f /tmp/afl_check.cc /tmp/afl_check_out
echo "Verified working AFL++ compiler: $AFL_CXX"

PROJECT_DIR="/mnt/d/Projects/SE-Lab/lab4/project"
FUZZ_RECORD_DIR="/mnt/d/Projects/SE-Lab/lab4/test/fuzz"
BUILD_FUZZ="$TOOLS_DIR/build_fuzz"
AFL_OUT="$TOOLS_DIR/afl_out"

rm -rf "$BUILD_FUZZ" "$AFL_OUT"

cmake -S "$PROJECT_DIR" -B "$BUILD_FUZZ" \
  -DCMAKE_CXX_COMPILER="$AFL_CXX" \
  -DCMAKE_BUILD_TYPE=Debug \
  -DSECONDHAND_BUILD_GTEST=OFF \
  -DSECONDHAND_BUILD_FUZZ=ON

cmake --build "$BUILD_FUZZ" --target secondhand_fuzz -j "$(nproc)"

echo "=== Verifying initial seeds do not crash ==="
for s in "$FUZZ_RECORD_DIR/seeds"/*.txt; do
  "$BUILD_FUZZ/secondhand_fuzz" "$s"
done

echo "=== Running AFL++ v4.21c for 20 seconds ==="
export AFL_I_DONT_CARE_ABOUT_MISSING_CRASHES=1
export AFL_SKIP_CPUFREQ=1
export AFL_NO_UI=1

"$TOOLS_DIR/aflpp/afl-fuzz" \
  -d \
  -i "$FUZZ_RECORD_DIR/seeds" \
  -o "$AFL_OUT" \
  -V 18 \
  -- "$BUILD_FUZZ/secondhand_fuzz" @@ | tee "$FUZZ_RECORD_DIR/afl_run_log.txt"

echo "=== Copying discovered crashes & stats to lab4/test/fuzz ==="
mkdir -p "$FUZZ_RECORD_DIR/crashes"
rm -f "$FUZZ_RECORD_DIR/crashes"/*
cp -f "$AFL_OUT/default/fuzzer_stats" "$FUZZ_RECORD_DIR/fuzzer_stats.txt"
for cf in "$AFL_OUT/default/crashes"/id:*; do
  if [ -f "$cf" ]; then
    base=$(basename "$cf" | tr ':' '_')
    cp -f "$cf" "$FUZZ_RECORD_DIR/crashes/$base"
  fi
done

echo "=== Saved crashes ==="
ls -la "$FUZZ_RECORD_DIR/crashes"

echo "=== Reproducing each crash deterministically ==="
{
  for cf in "$FUZZ_RECORD_DIR/crashes"/id_*; do
    [ -f "$cf" ] || continue
    echo "========================================================"
    echo "Crash sample: $(basename "$cf")"
    od -tx1 -tc "$cf" | head -n 6
    set +e
    "$BUILD_FUZZ/secondhand_fuzz" "$cf" 2>&1
    rc=$?
    set -e
    echo "Reproduced exit status: $rc"
  done
} | tee "$FUZZ_RECORD_DIR/crash_reproduction_log.txt"
