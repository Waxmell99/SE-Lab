cmake_minimum_required(VERSION 3.16)
project(SecondHandApiServer VERSION 1.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 1. Bundled offline SQLite3 amalgamation (zero external apt dependency)
add_library(sqlite3_bundled STATIC
  third_party/sqlite3/sqlite3.c
)
target_include_directories(sqlite3_bundled PUBLIC third_party/sqlite3)
target_compile_definitions(sqlite3_bundled PRIVATE
  SQLITE_THREADSAFE=1
  SQLITE_ENABLE_FTS5
)
find_package(Threads REQUIRED)
target_link_libraries(sqlite3_bundled PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

# 2. Core business logic static library reused from Lab 4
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
target_compile_options(secondhand_core PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_include_directories(secondhand_core PUBLIC
  include
  third_party/sqlite3
)
target_link_libraries(secondhand_core PUBLIC sqlite3_bundled)

# 3. HTTP API server executable
add_executable(secondhand_server
  src/api/api_service.cc
  src/api/http_server.cc
  src/server_main.cc
)
target_compile_options(secondhand_server PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_include_directories(secondhand_server PRIVATE
  include
  third_party/httplib
  third_party
)
target_link_libraries(secondhand_server PRIVATE
  secondhand_core
  Threads::Threads
)
