#!/usr/bin/env python3
"""Builds and runs the programs in test-code, and checks what they print and how they end.

    python scripts/verify_programs.py
    python scripts/verify_programs.py --compiler build/mialuc.exe
    python scripts/verify_programs.py --bless

Next to every program there is a file with the same name and the suffix `.expected`, which has
exactly what the program prints to the standard output, and then a line with its exit code.

A program is a file `<name>.mu` in test-code/x64 or test-code/wasm, or `main.mu` in a folder
below one of them, which is a program of several packages, whose other files are next to it and in
folders below it.

    test-code/x64    built for x64-win32 and run, with no input and in an empty directory, with
                     the arguments of PROGRAM_ARGUMENTS
    test-code/wasm   built for wasm and run under Node with the JavaScript next to it, `.client.js`
                     and, when the program has foreign procedures, `.imports.js`, as the playground
                     runs it, see scripts/run_wasm.js

The texts that the compiler writes of a program are built as well, though they are not compared:
the assembly of `dump-asm` for x64 and the `wat` target for WebAssembly.

`--bless` writes what the programs do to the `.expected` files, which is for when a program is
added or changed on purpose: look at the changes with git before committing them.

It needs Windows, which the programs of x64-win32 run on, and Node, which is on the path.

Exit status: 0 when everything is as expected, 1 when something is not, 2 when the arguments are
wrong or the compiler or Node is not there.
"""

import argparse
import difflib
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TEST_DIRECTORY = ROOT / "test-code"
RUN_WASM = ROOT / "scripts" / "run_wasm.js"

# The arguments that a program of test-code/x64 is run with, for the ones that read them.
PROGRAM_ARGUMENTS = {
    "command-line-arguments": ["one", "two words", "3"],
}

# A program that takes this long is stuck, as each one takes a fraction of a second.
RUN_SECONDS_MAX = 60

# The most lines of a difference that are shown for a program, so that one does not hide the others.
DIFFERENCE_LINES_MAX = 20


class Failure(Exception):
    """A program could not be built or run, with what was printed about it."""


def execute(arguments, directory):
    """Runs `arguments` in `directory` with no input, and returns the finished process."""
    try:
        return subprocess.run(arguments, cwd=directory, stdin=subprocess.DEVNULL,
                              capture_output=True, timeout=RUN_SECONDS_MAX)
    except subprocess.TimeoutExpired:
        raise Failure(f"did not end in {RUN_SECONDS_MAX} seconds")


def text_of(output):
    """Returns the bytes that were printed as text, with the line ends of every system as one."""
    # A byte that is not valid UTF-8 is shown as an escape, so that it is compared too.
    return output.decode("utf8", "backslashreplace").replace("\r\n", "\n")


def compile_program(compiler, arguments, program):
    """Runs the compiler on `program`, from the root of the project, which has to succeed."""
    source = program.relative_to(ROOT).as_posix()
    completed = execute([str(compiler)] + arguments + [source], ROOT)
    if completed.returncode != 0:
        message = text_of(completed.stderr)
        raise Failure(f"'{' '.join(arguments[:3])}' ended with status {completed.returncode}:\n"
                      f"{message}")


def result_of(completed):
    """Returns what a `.expected` file has for a program that ran: its output and its exit code."""
    text = text_of(completed.stdout)
    if text and not text.endswith("\n"):
        text += "\n(no line end at the end of the output)\n"
    return f"{text}exit code: {completed.returncode}\n"


def run_x64(compiler, program, directory):
    """Builds `program` for x64-win32 in `directory`, runs it, and returns its result."""
    executable = directory / "program.exe"
    compile_program(compiler, ["build", "--target", "x64-win32", "-o", str(executable)], program)
    compile_program(compiler, ["dump-asm", "--target", "x64-win32"], program)
    # An empty directory of its own, so that what a program writes stays out of the project.
    working_directory = directory / "run"
    working_directory.mkdir()
    arguments = PROGRAM_ARGUMENTS.get(program.stem, [])
    return result_of(execute([str(executable)] + arguments, working_directory))


def run_wasm(compiler, node, program, directory):
    """Builds `program` for WebAssembly in `directory`, runs it under Node with its JavaScript,
    and returns its result."""
    module = directory / "program.wasm"
    text = directory / "program.wat"
    compile_program(compiler, ["build", "--target", "wasm", "-o", str(module)], program)
    compile_program(compiler, ["build", "--target", "wat", "-o", str(text)], program)
    client = program.with_suffix(".client.js")
    if not client.exists():
        raise Failure(f"there is no {client.name}, which calls the program")
    arguments = [node, str(RUN_WASM), str(module), str(text), str(client)]
    imports = program.with_suffix(".imports.js")
    if imports.exists():
        arguments.append(str(imports))
    completed = execute(arguments, directory)
    # The runner prints what the program does to the standard output, so anything else is its own.
    if completed.stderr:
        raise Failure(f"Node printed:\n{text_of(completed.stderr)}")
    return result_of(completed)


def difference(expected, result):
    """Returns the lines that differ between the expected and the real result of a program."""
    lines = list(difflib.unified_diff(expected.splitlines(), result.splitlines(),
                                      "expected", "found", lineterm="", n=1))
    if len(lines) > DIFFERENCE_LINES_MAX:
        left_out = len(lines) - DIFFERENCE_LINES_MAX
        lines = lines[:DIFFERENCE_LINES_MAX] + [f"... {left_out} more lines"]
    return "\n".join(lines)


def check(name, expected_path, result, is_blessing):
    """Returns the failures of the result of the program `name`, or writes it with `--bless`."""
    if is_blessing:
        expected_path.write_text(result, encoding="utf8", newline="\n")
        return []
    if not expected_path.exists():
        return [f"{name}: there is no {expected_path.name}, run with --bless"]
    expected = expected_path.read_text(encoding="utf8").replace("\r\n", "\n")
    if expected != result:
        return [f"{name}: the program does not do what {expected_path.name} has:\n"
                f"{difference(expected, result)}"]
    return []


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--compiler", default=str(ROOT / "build" / "mialuc.exe"))
    parser.add_argument("--bless", action="store_true", help="write the expected results")
    arguments = parser.parse_args()

    compiler = Path(arguments.compiler).resolve()
    if not compiler.exists():
        compiler = compiler.with_suffix(".exe")
    if not compiler.exists():
        print(f"{arguments.compiler}: the compiler is not there, build it first", file=sys.stderr)
        return 2
    node = shutil.which("node")
    if node is None:
        print("node is not on the path, and the WebAssembly programs run on it", file=sys.stderr)
        return 2

    failures = []
    counts = {}
    for target in ("x64", "wasm"):
        directory = TEST_DIRECTORY / target
        programs = sorted(directory.glob("*.mu")) + sorted(directory.glob("*/main.mu"))
        counts[target] = len(programs)
        if not programs:
            failures.append(f"test-code/{target}: there are no programs")
        for program in programs:
            name = program.relative_to(ROOT).as_posix()
            with tempfile.TemporaryDirectory() as temporary:
                try:
                    if target == "x64":
                        result = run_x64(compiler, program, Path(temporary))
                    else:
                        result = run_wasm(compiler, node, program, Path(temporary))
                except Failure as failure:
                    failures.append(f"{name}: {failure}")
                    continue
            failures += check(name, program.with_suffix(".expected"), result, arguments.bless)
        for expected_path in sorted(directory.glob("**/*.expected")):
            if not expected_path.with_suffix(".mu").exists():
                name = expected_path.relative_to(ROOT).as_posix()
                failures.append(f"{name}: there is no program that it is the result of")

    for failure in failures:
        print(failure, file=sys.stderr)
    if failures:
        return 1
    print(f"{counts['x64']} x64-win32 programs and {counts['wasm']} WebAssembly programs checked.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
