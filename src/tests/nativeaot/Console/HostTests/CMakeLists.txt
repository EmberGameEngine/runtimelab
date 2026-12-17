# Tests of the consoles' OS layer that build and run on the build machine (Linux or macOS), with fakes for the
# parts that need a console. Run them with eng/consoles/run-host-tests.sh.
cmake_minimum_required(VERSION 3.20)
project(ConsoleHostTests C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

set(repo "${CMAKE_CURRENT_SOURCE_DIR}/../../../../..")
set(native "${repo}/src/native")
find_package(Threads REQUIRED)

add_executable(pal_console_tests
  pal_console_tests.c
  fakes.c
  "${native}/libs/System.Native/console/pal_console.c")
target_include_directories(pal_console_tests PRIVATE
  "${native}"
  "${native}/libs/Common"
  "${native}/libs/System.Native"
  "${repo}/src/coreclr/gc/console")
target_compile_options(pal_console_tests PRIVATE -Wall -Werror -Wno-unused-parameter)
target_link_libraries(pal_console_tests PRIVATE Threads::Threads)

enable_testing()
add_test(NAME pal_console_tests COMMAND pal_console_tests)

add_executable(consolewindow_tests
  consolewindow_tests.cpp
  "${repo}/src/coreclr/gc/console/consolewindow.cpp")
target_include_directories(consolewindow_tests PRIVATE "${repo}/src/coreclr/gc/console")
target_compile_options(consolewindow_tests PRIVATE -Wall -Werror -Wno-unused-parameter)
target_link_libraries(consolewindow_tests PRIVATE Threads::Threads)
add_test(NAME consolewindow_tests COMMAND consolewindow_tests)
