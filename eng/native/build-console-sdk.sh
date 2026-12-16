#!/usr/bin/env bash
# Builds the NativeAOT-LLVM runtime for a console and lays out the SDK in
# artifacts/bin/coreclr/<os>.arm.Release/aotsdk. The managed libraries come from the linux-arm build, in the
# artifacts of this repository or in MANAGED_ARTIFACTS. The framework assemblies come from the same place or from
# FRAMEWORK_ARTIFACTS: the big-endian build (IsBigEndian) only changes CoreLib and the runtime's private libraries,
# so a tree that builds only those (clr.nativeaotlibs) can take the framework of a little-endian build. The consoles
# take System.Security.Cryptography from the browser build of this repository instead: managed hashes and
# RandomNumberGenerator through System.Native, where the Unix build would load OpenSSL at run time. Called by
# eng/horizon/build-sdk.sh, eng/psp/build-sdk.sh and eng/wii/build-sdk.sh, which set up the console's SDK.
#
# clang and the LLVM tools come from LLVM_BIN, or else from the PATH.
#
# Usage: build-console-sdk.sh <horizon|psp|wii>
set -euo pipefail

os="${1:-}"
case "$os" in
  horizon|psp|wii) ;;
  *) echo "usage: $0 <horizon|psp|wii>" >&2; exit 1 ;;
esac
repo="$(cd "$(dirname "$0")/../.." && pwd -P)"
if [[ -n "${LLVM_BIN:-}" ]]; then
  llvm_bin="$LLVM_BIN"
elif clang="$(command -v clang)"; then
  llvm_bin="$(dirname "$clang")"
else
  echo "error: clang was not found. Set LLVM_BIN to the directory of clang and the LLVM tools." >&2
  exit 1
fi
# The build finds llvm-ar and the other binutils on the path.
export PATH="$llvm_bin:$PATH" CC="$llvm_bin/clang" CXX="$llvm_bin/clang++"
export __CMakeBinDir="$repo/artifacts/bin/coreclr/$os.arm.Release"

obj="$repo/artifacts/obj/coreclr/$os.arm.Release"
sdk="$__CMakeBinDir/aotsdk"
managed="${MANAGED_ARTIFACTS:-$repo/artifacts}"
managed_offsets="$managed/obj/coreclr/linux.arm.Release/nativeaot/Runtime/Llvm/AsmOffsets.cs"
private_libs="$managed/bin/coreclr/linux.arm.Release/aotsdk/llvm"
framework="${FRAMEWORK_ARTIFACTS:-$managed}/bin/microsoft.netcore.app.runtime.linux-arm/Release/runtimes/linux-arm/lib/net11.0"
crypto_project="src/libraries/System.Security.Cryptography/src/System.Security.Cryptography.csproj"
crypto="$repo/artifacts/bin/System.Security.Cryptography/Release/net11.0-browser/System.Security.Cryptography.dll"

mkdir -p "$repo/artifacts/obj"
"$repo/eng/native/version/copy_version_files.sh"
"$repo/eng/native/gen-buildsys.sh" "$repo/src/coreclr" "$obj" arm "$os" default Release ninja -DCLR_CMAKE_BUILD_LLVM_RUNTIME=1
ninja -C "$obj" -j "${JOBS:-6}" nativeaot
cmake --install "$obj" --component nativeaot

if ! cmp -s "$obj/nativeaot/Runtime/Llvm/AsmOffsets.cs" "$managed_offsets"; then
  echo "error: the linux-arm managed libraries were not built with the offsets of this runtime." >&2
  echo "Copy $obj/nativeaot/Runtime/Llvm/AsmOffsets.cs to $managed_offsets and rebuild them." >&2
  exit 1
fi
if [[ ! -f "$private_libs/System.Private.CoreLib.dll" ]]; then
  echo "error: build the linux-arm managed libraries first (clr.nativeaotlibs)." >&2
  exit 1
fi
if [[ ! -f "$framework/System.Runtime.dll" ]]; then
  echo "error: $framework has no framework assemblies. Build the linux-arm libs subset, or set FRAMEWORK_ARTIFACTS" >&2
  echo "to the artifacts of a tree that built them." >&2
  exit 1
fi

if [[ ! -f "$crypto" ]]; then
  echo "error: build the browser System.Security.Cryptography first:" >&2
  echo "./dotnet.sh build $crypto_project -c Release -f net11.0-browser -p:TargetOS=browser -p:TargetArchitecture=wasm -p:RuntimeFlavor=CoreCLR" >&2
  exit 1
fi

rm -rf "$sdk/llvm" "$sdk/framework"
mkdir -p "$sdk/llvm" "$sdk/framework"
cp "$private_libs"/*.dll "$sdk/llvm/"
cp "$framework"/*.dll "$sdk/framework/"
cp "$crypto" "$sdk/framework/"
