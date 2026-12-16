#!/usr/bin/env bash
# Builds the NativeAOT-LLVM runtime for the PS Vita and lays out the SDK in
# artifacts/bin/coreclr/vita.arm.Release/aotsdk. The managed libraries come from the linux-arm build.
# See docs/workflow/building/coreclr/nativeaot-llvm-vita.md.
set -euo pipefail

repo="$(cd "$(dirname "$0")/../.." && pwd -P)"
if [[ -z "${VITASDK:-}" ]]; then
  echo "error: set VITASDK to the VitaSDK installation." >&2
  exit 1
fi
export VITASDK

"$repo/eng/native/build-console-sdk.sh" vita
