# NAOT-LLVM: built by src/coreclr for the consoles, where the full System.Native does not build.
add_library(System.Native STATIC pal_console.c)
target_include_directories(System.Native PRIVATE
  ${CLR_SRC_NATIVE_DIR}/libs/Common
  ${CLR_SRC_NATIVE_DIR}/libs/System.Native
  ${CLR_DIR}/gc/console)
install_static_library(System.Native aotsdk nativeaot)
