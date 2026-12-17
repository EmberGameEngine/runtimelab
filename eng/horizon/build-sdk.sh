#!/usr/bin/env bash
# Builds the NativeAOT-LLVM runtime for Horizon (Nintendo 3DS) and lays out the SDK in
# artifacts/bin/coreclr/horizon.arm.Release/aotsdk. The managed libraries come from the linux-arm build.
# See docs/workflow/building/coreclr/nativeaot-llvm-horizon.md.
set -euo pipefail

repo="$(cd "$(dirname "$0")/../.." && pwd -P)"
if [[ -z "${DEVKITPRO:-}" ]]; then
  echo "error: set DEVKITPRO to the devkitPro installation." >&2
  exit 1
fi
export DEVKITPRO DEVKITARM="${DEVKITARM:-$DEVKITPRO/devkitARM}"

"$repo/eng/native/build-console-sdk.sh" horizon
cp "$repo/eng/horizon/strip-unaligned-relocs.py" "$repo/artifacts/bin/coreclr/horizon.arm.Release/aotsdk/"
