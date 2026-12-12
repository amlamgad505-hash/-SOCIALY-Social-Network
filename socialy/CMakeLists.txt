cmake_minimum_required(VERSION 3.16)
project(Socialy C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(MSVC)
  add_compile_options(/W3 /utf-8)
else()
  add_compile_options(-Wall -Wextra)
endif()
find_package(Threads REQUIRED)

# --- C++ data-structure core (your original project, refactored) ---
add_library(socialy_core STATIC core/SocialNetwork.cpp)
target_include_directories(socialy_core PUBLIC core)

# --- SQLite (vendored amalgamation) ---
add_library(sqlite3_lib STATIC third_party/sqlite3.c)
target_compile_definitions(sqlite3_lib PRIVATE SQLITE_THREADSAFE=1)
if(NOT MSVC)
  target_compile_options(sqlite3_lib PRIVATE -w)
  target_link_libraries(sqlite3_lib PUBLIC ${CMAKE_DL_LIBS})
endif()

# --- web server (HTTP + REST API + SQLite persistence) ---
add_executable(socialy_server server/main.cpp)
target_link_libraries(socialy_server PRIVATE socialy_core sqlite3_lib Threads::Threads)
if(WIN32)
  target_link_libraries(socialy_server PRIVATE ws2_32)
endif()

# --- console version + unit tests of the core ---
add_executable(socialy_cli cli/main_cli.cpp)
target_link_libraries(socialy_cli PRIVATE socialy_core)
add_executable(socialy_tests tests/test_core.cpp)
target_link_libraries(socialy_tests PRIVATE socialy_core)
enable_testing()
add_test(NAME core_tests COMMAND socialy_tests)
