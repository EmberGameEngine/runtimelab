#!/usr/bin/env bash
# Builds the NativeAOT-LLVM runtime for the Wii and lays out the SDK in
# artifacts/bin/coreclr/wii.arm.Release/aotsdk. The managed libraries come from the big-endian linux-arm build
# (clr.nativeaotlibs with /p:IsBigEndian=true); FRAMEWORK_ARTIFACTS can point at a tree with the framework.
set -euo pipefail

repo="$(cd "$(dirname "$0")/../.." && pwd -P)"
if [[ -z "${DEVKITPRO:-}" ]]; then
  echo "error: set DEVKITPRO to the devkitPro installation." >&2
  exit 1
fi
export DEVKITPRO DEVKITPPC="${DEVKITPPC:-$DEVKITPRO/devkitPPC}"

"$repo/eng/native/build-console-sdk.sh" wii
