#!/usr/bin/env bash
set -euo pipefail

TOOLS_DIR="$HOME/.cache/lab4_tools"
PROJECT_DIR="/mnt/d/Projects/SE-Lab/lab4/project"
TEST_DIR="/mnt/d/Projects/SE-Lab/lab4/test"
CPPCHECK="$TOOLS_DIR/cppcheck_custom/bin/cppcheck"
ESBMC="$TOOLS_DIR/esbmc/release/bin/esbmc"
GTEST_DIR="$TOOLS_DIR/root/usr/src/googletest"
BUILD_FIXED="$TOOLS_DIR/build_fixed"

echo "================ 1. Cppcheck Post-Fix Scan ================"
cd "$PROJECT_DIR"
"$CPPCHECK" --enable=warning,performance,portability --std=c++17 \
  -I include \
  --template='{file}:{line}: [{severity}] ({id}, CWE-{cwe}) {message}' \
  src 2>&1 | tee "$TEST_DIR/cppcheck_postfix_report.txt"

echo "================ 2. ESBMC Post-Fix Formal Verification ================"
FIXED_SRC="$TEST_DIR/esbmc/esbmc_verify_fixed.c"
{
  for fn in verify_double_free_fixed verify_tag_overflow_fixed verify_export_csv_memleak_fixed verify_contact_card_null_deref_fixed verify_search_pagination_overflow_fixed; do
    echo "--- Verifying $fn ---"
    "$ESBMC" "$FIXED_SRC" --function "$fn" --memory-leak-check --overflow-check --unwind 36 --no-unwinding-assertions | tail -n 5
  done
} | tee "$TEST_DIR/esbmc/out_postfix_all_passed.txt"

echo "================ 3. Build Fixed Project + GTest + Coverage + Fuzz Target ================"
rm -rf "$BUILD_FIXED"
cmake -S "$PROJECT_DIR" -B "$BUILD_FIXED" \
  -DSECONDHAND_ENABLE_COVERAGE=ON \
  -DSECONDHAND_BUILD_GTEST=ON \
  -DSECONDHAND_BUILD_FUZZ=ON \
  -DGTEST_SRC_DIR="$GTEST_DIR"
cmake --build "$BUILD_FIXED" -j "$(nproc)"

ctest --test-dir "$BUILD_FIXED" --output-on-failure -V | tee "$TEST_DIR/ctest_postfix_output.txt"

cd "$BUILD_FIXED"
gcov -b -c "CMakeFiles/secondhand_core.dir/src/domain/goods_state_machine.cc.o" | tee "$TEST_DIR/unit/gcov_postfix_summary.txt"

echo "================ 4. Replay All 6 AFL++ Crash Inputs Against Fixed Binary ================"
{
  for cf in "$TEST_DIR/fuzz/crashes"/id_*; do
    [ -f "$cf" ] || continue
    "$BUILD_FIXED/secondhand_fuzz" "$cf"
    echo "[PASS] Crash sample $(basename "$cf") exited cleanly with code $?"
  done
} | tee "$TEST_DIR/fuzz/crash_postfix_regression.txt"
