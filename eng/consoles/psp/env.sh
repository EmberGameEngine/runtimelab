# Environment of the PSP SDK build. Sourced by eng/consoles/build-console-sdk.sh.
# See docs/workflow/building/coreclr/nativeaot-llvm-psp.md.

# The container that the build-only CI job builds the runtime in.
CONSOLE_CI_IMAGE=pspdev/pspdev:latest

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd -P)"
if [[ -z "${PSPDEV:-}" ]]; then
  echo "error: set PSPDEV to the pspdev installation." >&2
  exit 1
fi
if [[ -z "${PSP_O32:-}" ]]; then
  echo "error: set PSP_O32 to the o32 sysroot that eng/consoles/psp/build-o32-sysroot.sh builds." >&2
  exit 1
fi
export PSPDEV PSP_O32

# The PSP runs the ARM runtime on MIPS: the runtime and the managed libraries are built for 32-bit ARM, like
# linux-arm, whose layouts the o32 ABI shares.
CONSOLE_ARCH=arm
MANAGED_ARCH=arm
MANAGED_RID=linux-arm

# LLVM's MIPS backend can fold 64-bit shifts by a variable amount to zero (see ExpandI64Shifts.cpp). The pass plugin
# that expands them goes into the SDK for the managed code, and the runtime is compiled with it too.
if [[ -n "${LLVM_BIN:-}" ]]; then
  llvm_bin="$LLVM_BIN"
elif clang="$(command -v clang)"; then
  llvm_bin="$(dirname "$clang")"
else
  echo "error: clang was not found. Set LLVM_BIN to the directory of clang and the LLVM tools." >&2
  exit 1
fi
sdk="$repo/artifacts/bin/coreclr/psp.$CONSOLE_ARCH.Release/aotsdk"
if [[ "$(uname)" == Darwin ]]; then
  # The plugin takes LLVM's symbols from clang when it is loaded.
  export PSP_PASS_PLUGIN="$sdk/ExpandI64Shifts.dylib"
  plugin_link=-Wl,-undefined,dynamic_lookup
else
  export PSP_PASS_PLUGIN="$sdk/ExpandI64Shifts.so"
  plugin_link=-shared
fi
cxxflags="$("$llvm_bin/llvm-config" --cxxflags)"
[[ "$("$llvm_bin/llvm-config" --has-rtti)" == YES ]] || cxxflags+=" -fno-rtti"
mkdir -p "$sdk"
# shellcheck disable=SC2086 # cxxflags holds several flags.
"$llvm_bin/clang++" -shared -fPIC -O2 -DNDEBUG $cxxflags "$plugin_link" \
  "$repo/eng/consoles/psp/ExpandI64Shifts.cpp" -o "$PSP_PASS_PLUGIN"

# CMake keeps the compiler flags of the first configuration, so a build directory from before the plugin would
# compile the runtime without it.
cache="$repo/artifacts/obj/coreclr/psp.$CONSOLE_ARCH.Release/CMakeCache.txt"
if [[ -f "$cache" ]] && ! grep -q -- "-fpass-plugin=$PSP_PASS_PLUGIN" "$cache"; then
  echo "error: $(dirname "$cache") was configured without the pass plugin. Delete it and run this script again." >&2
  exit 1
fi
