# NAOT-LLVM: the embedded platform family: systems without virtual memory, signals, a dynamic linker or procfs, on newlib
# or a similar C library (the Nintendo 3DS, Nintendo Switch, PS Vita, PSP and Wii today, and bare-metal or RTOS boards
# would share it).
# An embedded platform is any CLR_CMAKE_TARGET_OS with a CMake toolchain file in eng/native/embedded, which
# gen-buildsys.sh passes to CMake. They are cross compiled with bare-metal toolchains, so the target also names the host.
# An embedded platform whose CPU is AArch64 (the toolchain file's CMAKE_SYSTEM_PROCESSOR) builds the runtime with the
# ARM64 model, for managed code compiled for linux-arm64. Every other embedded platform builds the runtime with the ARM
# model, because its managed code is compiled for linux-arm (or armeb), whose layouts the ABI of the platform shares,
# whatever its CPU.
#
# Included by configureplatform.cmake. configurecompiler.cmake calls naot_embedded_add_compile_definitions.
#
# The toolchain file of an embedded platform can set:
#   NAOT_EMBEDDED_SMALL_GC_SEGMENTS  the GC reserves small segments (FEATURE_SMALL_GC_SEGMENTS), for platforms whose GC
#                                    window is a few MB of memory taken at startup.
#   NAOT_EMBEDDED_STACK_SIZE_GRANULARITY  the thread stacks that the runtime and System.Native create are a multiple of
#                                         this size, for platforms whose pthreads only take whole pages.
#   NAOT_EMBEDDED_TRYRUN             the platform's answers to the checks that cannot run when cross compiling (see
#                                    tryrun.embedded.cmake).

if(DEFINED CLR_CMAKE_TARGET_OS AND NOT CLR_CMAKE_TARGET_OS STREQUAL "" AND EXISTS "${CMAKE_CURRENT_LIST_DIR}/embedded/${CLR_CMAKE_TARGET_OS}.toolchain.cmake")
    string(TOUPPER "${CLR_CMAKE_TARGET_OS}" naot_embedded_os)

    set(CLR_CMAKE_HOST_OS ${CLR_CMAKE_TARGET_OS})
    set(CLR_CMAKE_HOST_UNIX 1)
    if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
        set(CLR_CMAKE_HOST_UNIX_ARM64 1)
    else()
        # TODO-LLVM: the embedded platforms whose CPU is not ARM build the runtime with the ARM model; remove once ILC
        #   and the LLVM JIT target MIPS32 and PowerPC32. See issue #428.
        set(CLR_CMAKE_HOST_UNIX_ARM 1)
    endif()
    set(CLR_CMAKE_HOST_${naot_embedded_os} 1)
    set(CLR_CMAKE_HOST_EMBEDDED 1)

    # The embedded platforms share an OS layer on newlib, without mmap, signals or a dynamic linker. Only the NativeAOT
    # runtime for the LLVM backend and part of System.Native are built for them.
    set(CLR_CMAKE_TARGET_UNIX 1)
    set(CLR_CMAKE_TARGET_${naot_embedded_os} 1)
    set(CLR_CMAKE_TARGET_EMBEDDED 1)
endif()

macro(naot_embedded_add_compile_definitions)
    if(CLR_CMAKE_TARGET_EMBEDDED)
        string(TOUPPER "${CLR_CMAKE_TARGET_OS}" naot_embedded_os)
        add_compile_definitions($<$<NOT:$<BOOL:$<TARGET_PROPERTY:IGNORE_DEFAULT_TARGET_OS>>>:TARGET_${naot_embedded_os}>)
        add_compile_definitions($<$<NOT:$<BOOL:$<TARGET_PROPERTY:IGNORE_DEFAULT_TARGET_OS>>>:TARGET_EMBEDDED>)
        # The runtime and the GC test BIGENDIAN to pick their byte order, as minipal's configure.cmake does.
        if(CMAKE_C_BYTE_ORDER STREQUAL "BIG_ENDIAN")
            add_compile_definitions(BIGENDIAN)
        endif()
        if(NAOT_EMBEDDED_SMALL_GC_SEGMENTS)
            add_compile_definitions(FEATURE_SMALL_GC_SEGMENTS)
        endif()
        if(NAOT_EMBEDDED_STACK_SIZE_GRANULARITY)
            add_compile_definitions(EMBEDDED_STACK_SIZE_GRANULARITY=${NAOT_EMBEDDED_STACK_SIZE_GRANULARITY})
        endif()
    endif()
endmacro()
