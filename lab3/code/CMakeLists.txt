cmake_minimum_required(VERSION 3.16)
project(SecondHandTradingSystem VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MINGW)
  add_compile_options(-Wall -Wextra -Wno-unused-parameter -finput-charset=UTF-8 -fexec-charset=UTF-8)
endif()

# Locate SQLite3 (supports MinGW opt installation as well as standard paths)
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
    "/usr/lib"
)

if(NOT SQLITE3_INCLUDE_DIR OR NOT SQLITE3_LIBRARY)
  message(FATAL_ERROR "SQLite3 not found. Please install libsqlite3 or set SQLITE3_INCLUDE_DIR / SQLITE3_LIBRARY.")
endif()
message(STATUS "Found SQLite3 include: ${SQLITE3_INCLUDE_DIR}")
message(STATUS "Found SQLite3 library: ${SQLITE3_LIBRARY}")

# 1. Third-party Dear ImGui static library (excluded from project LOC & cpplint)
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
if(WIN32)
  target_link_libraries(imgui_lib PUBLIC d3d11 dxgi d3dcompiler dwmapi)
endif()

# 2. Core business logic static library (domain + repository + 10 services)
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

# 3. Desktop GUI application (Dear ImGui + Win32 + DirectX 11)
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

# 4. Unit & integration test suite (CTest)
enable_testing()
add_executable(secondhand_tests
  tests/test_runner.cc
)
target_link_libraries(secondhand_tests PRIVATE secondhand_core)
if(MINGW)
  target_link_options(secondhand_tests PRIVATE -static-libgcc -static-libstdc++)
endif()
add_test(NAME SecondHandCoreTests COMMAND secondhand_tests)
