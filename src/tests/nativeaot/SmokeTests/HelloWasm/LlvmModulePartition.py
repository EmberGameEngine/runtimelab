# Licensed to the .NET Foundation under one or more agreements.
# The .NET Foundation licenses this file to you under the MIT license.

"""From the published project's directory run
python LlvmModulePartition.py <path-to-ilc> <path-to-Release.ilc.rsp>
using a normal HelloWasm release response file (no optional diagnostic outputs).
"""

import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile


def check(ilc, response):
    args = response.read_text(encoding="utf-8-sig").splitlines()
    output = next(line[3:] for line in args if line.startswith("-o:"))
    args = [line for line in args if not line.startswith((
        "-o:", "--exportsfile:", "--codegenopt:LlvmModulePartition=",
        "--codegenopt:MaxLlvmModuleCount=", "--parallelism:"))]

    with tempfile.TemporaryDirectory(dir=".") as scratch:
        root = Path(scratch)
        rsp = root / "test.rsp"

        def compile_modules(mode=None, count=8, jobs=4):
            options = [f"-o:{root / Path(output).name}", f"--exportsfile:{root / 'test.exports'}",
                       f"--codegenopt:MaxLlvmModuleCount={count}", f"--parallelism:{jobs}"]
            if mode:
                options.append(f"--codegenopt:LlvmModulePartition={mode}")
            rsp.write_text("\n".join(args + options) + "\n", encoding="utf-8")
            result = subprocess.run([ilc, "@" + str(rsp)], capture_output=True, text=True)
            if mode == "invalid":
                assert result.returncode and "LlvmModulePartition" in result.stderr + result.stdout
                return
            assert result.returncode == 0, result.stderr + result.stdout
            files = list(root.glob("*.bc"))
            assert len(files) == count
            return {f.name: hashlib.sha256(f.read_bytes()).digest() for f in files}

        compile_modules("invalid")
        compile_modules("method", count=1)
        default = compile_modules()
        assert default == compile_modules("type")
        by_method = compile_modules("method")
        assert by_method != default
        assert by_method == compile_modules("method", jobs=1)


if __name__ == "__main__":
    check(sys.argv[1], Path(sys.argv[2]))
