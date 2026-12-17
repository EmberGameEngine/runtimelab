# Tests of the embedded platforms' OS layer that build and run on the build machine (Linux or macOS), with fakes for the
# parts that need an embedded platform. Run them with eng/embedded/run-host-tests.sh.
cmake_minimum_required(VERSION 3.20)
project(EmbeddedHostTests C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

set(repo "${CMAKE_CURRENT_SOURCE_DIR}/../../../../..")
set(native "${repo}/src/native")
find_package(Threads REQUIRED)

enable_testing()

# The tests of System.Native, with the monitors on the clock of pthread_condattr_setclock (HAVE_PTHREAD_CONDATTR_SETCLOCK
# is 1) and on CLOCK_REALTIME, as on the platforms whose pthreads wait on it.
foreach(setclock 1 0)
  set(target pal_embedded_tests_setclock${setclock})
  add_executable(${target}
    pal_embedded_tests.c
    fakes.c
    "${native}/libs/System.Native/embedded/pal_embedded.c")
  target_include_directories(${target} PRIVATE
    "${native}"
    "${native}/libs/Common"
    "${native}/libs/System.Native"
    "${repo}/src/coreclr/gc/embedded")
  target_compile_definitions(${target} PRIVATE HAVE_PTHREAD_CONDATTR_SETCLOCK=${setclock})
  target_compile_options(${target} PRIVATE -Wall -Werror -Wno-unused-parameter)
  target_link_libraries(${target} PRIVATE Threads::Threads)
  add_test(NAME ${target} COMMAND ${target})
endforeach()

add_executable(embeddedwindow_tests
  embeddedwindow_tests.cpp
  "${repo}/src/coreclr/gc/embedded/embeddedwindow.cpp")
target_include_directories(embeddedwindow_tests PRIVATE "${repo}/src/coreclr/gc/embedded")
target_compile_options(embeddedwindow_tests PRIVATE -Wall -Werror -Wno-unused-parameter)
target_link_libraries(embeddedwindow_tests PRIVATE Threads::Threads)
add_test(NAME embeddedwindow_tests COMMAND embeddedwindow_tests)
