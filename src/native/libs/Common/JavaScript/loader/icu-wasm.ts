// NAOT-LLVM: ICU data files can be served as WebAssembly modules ("WrapIcuDataInWasm" of the build tasks). The
// module is a single custom section ("icudata") that holds the file; this reads it back without compiling the module.

const wasmMagic = [0x00, 0x61, 0x73, 0x6D];
const icuSectionName = "icudata";

export function unwrapIcuData(bytes: Uint8Array): Uint8Array {
    if (bytes.length < 8 || wasmMagic.some((b, i) => bytes[i] !== b)) {
        return bytes; // a bare data file
    }

    let pos = 8;
    const readLeb128 = (): number => {
        let result = 0;
        let shift = 0;
        let b;
        do {
            b = bytes[pos++];
            result |= (b & 0x7F) << shift;
            shift += 7;
        } while (b & 0x80);
        return result >>> 0;
    };

    while (pos < bytes.length) {
        const id = bytes[pos++];
        const size = readLeb128();
        const end = pos + size;
        if (id === 0) {
            const nameLength = readLeb128();
            const name = String.fromCharCode(...bytes.subarray(pos, pos + nameLength));
            pos += nameLength;
            if (name === icuSectionName) {
                return bytes.subarray(pos, end);
            }
        }
        pos = end;
    }

    throw new Error("The ICU data module has no 'icudata' section");
}
