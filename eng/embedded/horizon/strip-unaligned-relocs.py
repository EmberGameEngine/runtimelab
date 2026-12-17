#!/usr/bin/env python3
# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

# Prepares a Horizon (Nintendo 3DS) ELF that contains NativeAOT-LLVM code for 3dsxtool.
#
# The unwind and EH info that ILC emits is byte packed, so some of its pointers are not 4-byte aligned. The
# 3dsx format can only relocate aligned words and 3dsxtool rejects the ELF. The 3dsx loaders map the segments
# at their link addresses (the code at 0x00100000, each segment page aligned after the previous one), so the
# linked value of such a pointer is already the right one. This drops the unaligned relocations of loadable
# sections, which keeps those values, and leaves all other relocations to 3dsxtool.
#
# Usage: strip-unaligned-relocs.py <file.elf>   (edits the file in place)

import struct
import sys

SHT_REL = 9
SHF_ALLOC = 0x2


def main(path):
    with open(path, "r+b") as f:
        image = bytearray(f.read())
        if image[:4] != b"\x7fELF" or image[4] != 1 or image[5] != 1:
            sys.exit(f"{path}: not a little-endian ELF32 file")

        shoff, = struct.unpack_from("<I", image, 0x20)
        shentsize, shnum = struct.unpack_from("<HH", image, 0x2E)

        def section(index):
            return struct.unpack_from("<10I", image, shoff + index * shentsize)

        stripped = 0
        for index in range(shnum):
            _, sh_type, _, _, sh_offset, sh_size, _, sh_info, _, sh_entsize = section(index)
            if sh_type != SHT_REL or section(sh_info)[2] & SHF_ALLOC == 0:
                continue
            for entry in range(sh_offset, sh_offset + sh_size, sh_entsize):
                r_offset, _ = struct.unpack_from("<II", image, entry)
                if r_offset & 3:
                    # 3dsxtool skips a relocation outside of its section; R_ARM_NONE marks it as unused.
                    struct.pack_into("<II", image, entry, 0, 0)
                    stripped += 1

        f.seek(0)
        f.write(image)
    print(f"{path}: dropped {stripped} unaligned relocations")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__ or "usage: strip-unaligned-relocs.py <file.elf>")
    main(sys.argv[1])
