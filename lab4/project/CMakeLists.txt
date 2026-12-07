cmake_minimum_required(VERSION 3.16)
project(SecondHandTradingSystem VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(WIN32)
  set(_default_build_gui ON)
else()
  set(_default_build_gui OFF)
endif()

option(SECONDHAND_BUILD_GUI "Build Win32 + DirectX11 Dear ImGui desktop app" ${_default_build_gui})
option(SECONDHAND_ENABLE_COVERAGE "Enable GCC/Clang gcov coverage flags" OFF)
option(SECONDHAND_BUILD_GTEST "Build GoogleTest unit & integration test suites if GTest is found" ON)
option(SECONDHAND_BUILD_FUZZ "Build fuzzing target for AFL++" OFF)

if(MINGW)
  add_compile_options(-Wall -Wextra -Wno-unused-parameter -finput-charset=UTF-8 -fexec-charset=UTF-8)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

if(SECONDHAND_ENABLE_COVERAGE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(--coverage -O0 -g)
  add_link_options(--coverage)
endif()

# Locate SQLite3 (supports Ubuntu multiarch, CMake FindSQLite3, and Windows MinGW)
find_path(SQLITE3_INCLUDE_DIR
  NAMES sqlite3.h
  HINTS
    "D:/mingw64/opt/include"
    "$ENV{MINGW_PREFIX}/include"
    "/usr/include"
)
find_library(SQLITE3_LIBRARY
  NAMES sqlite3 libsqlite3
  HINTS
    "D:/mingw64/opt/lib"
    "$ENV{MINGW_PREFIX}/lib"
    "/usr/lib/x86_64-linux-gnu"
    "/usr/lib"
)

if(NOT SQLITE3_INCLUDE_DIR OR NOT SQLITE3_LIBRARY)
  message(FATAL_ERROR "SQLite3 not found. Please install libsqlite3-dev or set SQLITE3_INCLUDE_DIR / SQLITE3_LIBRARY.")
endif()
message(STATUS "Found SQLite3 include: ${SQLITE3_INCLUDE_DIR}")
message(STATUS "Found SQLite3 library: ${SQLITE3_LIBRARY}")

# 1. Core business logic static library (domain + repository + 10 services)
add_library(secondhand_core STATIC
  src/common/clock.cc
  src/common/security.cc
  src/domain/enums.cc
  src/domain/entities.cc
  src/domain/goods_state_machine.cc
  src/repository/database.cc
  src/repository/repositories.cc
  src/service/auth_service.cc
  src/service/category_service.cc
  src/service/goods_service.cc
  src/service/reservation_service.cc
  src/service/governance_service.cc
  src/service/platform_service.cc
  src/service/app_context.cc
)
target_include_directories(secondhand_core PUBLIC
  include
  ${SQLITE3_INCLUDE_DIR}
)
target_link_libraries(secondhand_core PUBLIC ${SQLITE3_LIBRARY})
if(UNIX)
  find_package(Threads REQUIRED)
  target_link_libraries(secondhand_core PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
endif()

# 2. Optional Desktop GUI application (Dear ImGui + Win32 + DirectX 11)
if(SECONDHAND_BUILD_GUI AND WIN32)
  add_library(imgui_lib STATIC
    third_party/imgui/imgui.cpp
    third_party/imgui/imgui_draw.cpp
    third_party/imgui/imgui_tables.cpp
    third_party/imgui/imgui_widgets.cpp
    third_party/imgui/backends/imgui_impl_win32.cpp
    third_party/imgui/backends/imgui_impl_dx11.cpp
  )
  target_include_directories(imgui_lib PUBLIC
    third_party
    third_party/imgui
    third_party/imgui/backends
  )
  target_link_libraries(imgui_lib PUBLIC d3d11 dxgi d3dcompiler dwmapi)

  add_executable(secondhand_app
    src/gui/theme_and_widgets.cc
    src/gui/auth_view.cc
    src/gui/buyer_seller_view.cc
    src/gui/admin_view.cc
    src/gui/app_gui.cc
    src/main.cc
  )
  target_link_libraries(secondhand_app PRIVATE
    secondhand_core
    imgui_lib
  )
  if(MINGW)
    target_link_options(secondhand_app PRIVATE -static-libgcc -static-libstdc++)
  endif()
endif()

# 3. Baseline end-to-end scenario test suite (CTest)
enable_testing()
add_executable(secondhand_tests
  tests/test_runner.cc
)
target_link_libraries(secondhand_tests PRIVATE secondhand_core)
if(MINGW AND NOT SECONDHAND_ENABLE_COVERAGE)
  target_link_options(secondhand_tests PRIVATE -static-libgcc -static-libstdc++)
endif()
add_test(NAME SecondHandCoreTests COMMAND secondhand_tests)

# 4. GoogleTest unit & integration tests (supports system GTest or GTEST_SRC_DIR)
if(SECONDHAND_BUILD_GTEST)
  find_package(GTest QUIET)
  if(NOT GTest_FOUND AND DEFINED GTEST_SRC_DIR AND EXISTS "${GTEST_SRC_DIR}/CMakeLists.txt")
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    add_subdirectory("${GTEST_SRC_DIR}" "${CMAKE_BINARY_DIR}/googletest-build" EXCLUDE_FROM_ALL)
    set(GTest_FOUND TRUE)
  elseif(NOT GTest_FOUND AND EXISTS "/usr/src/googletest/CMakeLists.txt")
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    add_subdirectory("/usr/src/googletest" "${CMAKE_BINARY_DIR}/googletest-build" EXCLUDE_FROM_ALL)
    set(GTest_FOUND TRUE)
  endif()

  if(GTest_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/unit_gtest.cc")
    add_executable(secondhand_unit_gtest tests/unit_gtest.cc)
    target_link_libraries(secondhand_unit_gtest PRIVATE secondhand_core GTest::gtest_main)
    add_test(NAME SecondHandUnitGTest COMMAND secondhand_unit_gtest)
  endif()

  if(GTest_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration_gtest.cc")
    add_executable(secondhand_integration_gtest tests/integration_gtest.cc)
    target_link_libraries(secondhand_integration_gtest PRIVATE secondhand_core GTest::gtest_main)
    add_test(NAME SecondHandIntegrationGTest COMMAND secondhand_integration_gtest)
  endif()
endif()

# 5. Optional AFL++ Fuzzing harness target
if(SECONDHAND_BUILD_FUZZ AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz_harness.cc")
  add_executable(secondhand_fuzz tests/fuzz_harness.cc)
  target_link_libraries(secondhand_fuzz PRIVATE secondhand_core)
endif()
