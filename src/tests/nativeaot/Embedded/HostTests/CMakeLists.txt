# Tests of the embedded platforms' OS layer that build and run on the build machine (Linux or macOS), with fakes for the
# parts that need an embedded platform. Run them with eng/embedded/run-host-tests.sh.
cmake_minimum_required(VERSION 3.20)
project(EmbeddedHostTests C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

set(repo "${CMAKE_CURRENT_SOURCE_DIR}/../../../../..")
set(native "${repo}/src/native")
find_package(Threads REQUIRED)

add_executable(pal_embedded_tests
  pal_embedded_tests.c
  fakes.c
  "${native}/libs/System.Native/embedded/pal_embedded.c")
target_include_directories(pal_embedded_tests PRIVATE
  "${native}"
  "${native}/libs/Common"
  "${native}/libs/System.Native"
  "${repo}/src/coreclr/gc/embedded")
target_compile_options(pal_embedded_tests PRIVATE -Wall -Werror -Wno-unused-parameter)
target_link_libraries(pal_embedded_tests PRIVATE Threads::Threads)

enable_testing()
add_test(NAME pal_embedded_tests COMMAND pal_embedded_tests)

add_executable(embeddedwindow_tests
  embeddedwindow_tests.cpp
  "${repo}/src/coreclr/gc/embedded/embeddedwindow.cpp")
target_include_directories(embeddedwindow_tests PRIVATE "${repo}/src/coreclr/gc/embedded")
target_compile_options(embeddedwindow_tests PRIVATE -Wall -Werror -Wno-unused-parameter)
target_link_libraries(embeddedwindow_tests PRIVATE Threads::Threads)
add_test(NAME embeddedwindow_tests COMMAND embeddedwindow_tests)
