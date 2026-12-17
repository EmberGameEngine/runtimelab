# NAOT-LLVM: CMake toolchain for the PS Vita. clang compiles against the newlib, libstdc++ and Vita headers of
# VitaSDK, and the LLVM tools next to clang archive. Only the configuration checks link programs, with
# VitaSDK's gcc driver, so that they see what newlib and pthread-embedded provide.

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR armv7-a)

set(VITASDK "$ENV{VITASDK}")
if(NOT EXISTS "${VITASDK}/bin/arm-vita-eabi-gcc" OR NOT EXISTS "${VITASDK}/arm-vita-eabi/include/psp2/kernel/sysmem.h")
  message(FATAL_ERROR "VitaSDK was not found. Set VITASDK to its installation.")
endif()

set(triple armv7a-none-eabihf)
set(CMAKE_C_COMPILER_TARGET ${triple})
set(CMAKE_CXX_COMPILER_TARGET ${triple})
set(CMAKE_ASM_COMPILER_TARGET ${triple})

execute_process(COMMAND "${VITASDK}/bin/arm-vita-eabi-gcc" -dumpversion OUTPUT_VARIABLE gcc_version OUTPUT_STRIP_TRAILING_WHITESPACE)
set(sysroot "${VITASDK}/arm-vita-eabi")
set(cxx_include "${sysroot}/include/c++/${gcc_version}")
# The Cortex-A9 (ARMv7-A, NEON) in Thumb-2, as VitaSDK builds its libraries. Thread locals are emulated, as in
# VitaSDK's gcc: vita-elf-create only takes local-exec TLS, which the managed code does not use, and Vita3K
# does not set up native TLS. VitaSDK's gcc defines __vita__, and newlib's headers depend on it. These are
# the initial flags, rather than compile options, so that the configuration checks use them too.
# pthread-embedded always waits on conditions with CLOCK_REALTIME, whatever clock pthread_condattr_setclock was
# given, so the runtime and System.Native use it for their conditions (see embeddedthread.h).
set(vita_flags "--sysroot=${sysroot} -mthumb -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -femulated-tls -D__vita__ -DEMBEDDED_COND_CLOCK=CLOCK_REALTIME")
set(CMAKE_C_FLAGS_INIT "${vita_flags}")
set(CMAKE_CXX_FLAGS_INIT "${vita_flags} -nostdinc++ -isystem ${cxx_include} -isystem ${cxx_include}/arm-vita-eabi")
set(CMAKE_ASM_FLAGS_INIT "${vita_flags}")

# pthread-embedded must be linked whole: libgcc's emulated TLS and libstdc++'s thread-local destructors only
# use pthreads if they find them.
set(link_flags "-pthread -Wl,--no-enum-size-warning")
set(CMAKE_C_LINK_EXECUTABLE "${VITASDK}/bin/arm-vita-eabi-gcc ${link_flags} <LINK_FLAGS> <OBJECTS> -o <TARGET> <LINK_LIBRARIES>")
set(CMAKE_CXX_LINK_EXECUTABLE "${VITASDK}/bin/arm-vita-eabi-g++ ${link_flags} <LINK_FLAGS> <OBJECTS> -o <TARGET> <LINK_LIBRARIES>")

set(CMAKE_FIND_ROOT_PATH "${sysroot}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

# The configuration checks that run a program cannot run on the build machine; both fail on the PS Vita.
set(HAVE_SCHED_GETCPU_EXITCODE 1 CACHE STRING "")
set(HAVE_PROCFS_STATM_EXITCODE 1 CACHE STRING "")
