cmake_minimum_required(VERSION 3.14)
project(Detoprox LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(SQLite3 REQUIRED)
find_package(Threads REQUIRED)

add_executable(dpx src/main.cpp)
target_link_libraries(dpx PRIVATE SQLite::SQLite3 Threads::Threads)
if(WIN32)
  target_link_libraries(dpx PRIVATE ws2_32 bcrypt)
endif()
target_compile_options(dpx PRIVATE -Wall -Wextra)

add_executable(test_core tests/test_core.cpp)

enable_testing()
add_test(NAME core COMMAND test_core)
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME e2e COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/e2e.py $<TARGET_FILE:dpx>)
endif()

install(TARGETS dpx RUNTIME DESTINATION bin)
