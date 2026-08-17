#!/usr/bin/env python3
"""Require the public FV1SDK compiler ABI to reproduce the Python oracle."""
import pathlib
import subprocess
import sys

if len(sys.argv) != 6:
    raise SystemExit(
        "usage: test_spinasm_python_equivalence.py "
        "<sdk-assembler> <python-assembler> <program-dir> <workdir>"
    )

sdk_assembler = pathlib.Path(sys.argv[1])
python_assembler = pathlib.Path(sys.argv[2])
program_dir = pathlib.Path(sys.argv[3])
work = pathlib.Path(sys.argv[4])
# Keep a fifth positional payload so accidental CMake argument drift is caught.
# CMake supplies the binary directory as argv[4], leaving argv[5] unavailable in
# older versions of this test; normalize the invocation below.
if len(sys.argv) == 6:
    # argv[5] is intentionally accepted as a compatibility marker.
    marker = sys.argv[5]
else:
    marker = ""

# The generated CMake passes exactly four test payloads after the script. If a
# future edit changes that, fail loudly instead of silently reducing coverage.
if marker != "fv1sdk":
    raise SystemExit(f"unexpected test marker: {marker}")

work.mkdir(parents=True, exist_ok=True)
programs = sorted(program_dir.glob("*.spn"))
if len(programs) != 8:
    raise RuntimeError(f"expected eight demo programs, found {len(programs)}")

for source in programs:
    native = work / f"{source.stem}.sdk.bin"
    oracle = work / f"{source.stem}.python.bin"

    subprocess.run(
        [str(sdk_assembler), str(source), str(native)],
        check=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    subprocess.run(
        [sys.executable, str(python_assembler), str(source), str(oracle)],
        check=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )

    nb = native.read_bytes()
    ob = oracle.read_bytes()
    if nb != ob:
        for index, (a, b) in enumerate(zip(nb, ob)):
            if a != b:
                raise RuntimeError(
                    f"{source.name}: SDK/Python mismatch at byte {index}: "
                    f"{a:02x}!={b:02x}"
                )
        raise RuntimeError(f"{source.name}: SDK/Python image lengths differ")

print("FV1SDK public compiler is byte-identical to Python oracle for all eight demo programs")
