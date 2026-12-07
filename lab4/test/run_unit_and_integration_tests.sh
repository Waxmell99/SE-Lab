#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="/mnt/d/Projects/SE-Lab/lab4/project"
TEST_RECORD_DIR="/mnt/d/Projects/SE-Lab/lab4/test"
BUILD_DIR="$HOME/.cache/lab4_tools/build_cov"
GTEST_DIR="$HOME/.cache/lab4_tools/root/usr/src/googletest"

mkdir -p "$TEST_RECORD_DIR/unit" "$TEST_RECORD_DIR/integration"
rm -rf "$BUILD_DIR"

cmake -S "$PROJECT_DIR" -B "$BUILD_DIR" \
  -DSECONDHAND_ENABLE_COVERAGE=ON \
  -DSECONDHAND_BUILD_GTEST=ON \
  -DGTEST_SRC_DIR="$GTEST_DIR"

cmake --build "$BUILD_DIR" -j "$(nproc)"

echo "=== 1. Running GoogleTest Unit Test Suite ==="
"$BUILD_DIR/secondhand_unit_gtest" | tee "$TEST_RECORD_DIR/unit/unit_gtest_output.txt"

echo "=== 2. Computing gcov Statement & Branch Coverage for GoodsStateMachine ==="
OBJ_DIR="$BUILD_DIR/CMakeFiles/secondhand_core.dir/src/domain"
cd "$BUILD_DIR"
gcov -b -c "$OBJ_DIR/goods_state_machine.cc.o" | tee "$TEST_RECORD_DIR/unit/gcov_goods_state_machine_summary.txt"
cp -f goods_state_machine.cc.gcov "$TEST_RECORD_DIR/unit/goods_state_machine.cc.gcov"

echo "=== 3. Running GoogleTest Bottom-Up Integration Test Suite ==="
"$BUILD_DIR/secondhand_integration_gtest" | tee "$TEST_RECORD_DIR/integration/integration_gtest_output.txt"

echo "=== 4. Running Full CTest Suite ==="
ctest --test-dir "$BUILD_DIR" --output-on-failure -V | tee "$TEST_RECORD_DIR/ctest_all_output.txt"
