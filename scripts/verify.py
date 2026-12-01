#!/usr/bin/env python3
"""Runs every check of the project on a compiler that is built, which is what CI runs on a push.

    python scripts/verify.py
    python scripts/verify.py --compiler build/mialuc.exe

The checks, each of which can be run alone:

    scripts/verify_programs.py   the programs in test-code do what their `.expected` files have
    scripts/verify_errors.py     the compiler rejects the programs in test-code/errors as expected
    scripts/verify_grammar.py    the grammar accepts the programs of the project

Every check is run, also after one that failed.

Exit status: 0 when every check passes, 1 when one does not.
"""

import argparse
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# The programs that the grammar is checked against. The ones in test-code/errors are rejected on
# purpose. MISSING: src/mialudoc/mialudoc.mu, which nests blocks deeper than the grammar has rules
# for, which are the first four levels, see grammar.ebnf.
GRAMMAR_PROGRAMS = [
    "test-code/x64/**/*.mu",
    "test-code/wasm/**/*.mu",
    "src/mialu-std/*.mu",
    "scripts/*.mu",
    "examples/*/*.mu",
]


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--compiler", default=str(ROOT / "build" / "mialuc.exe"))
    arguments = parser.parse_args()

    grammar_programs = []
    for pattern in GRAMMAR_PROGRAMS:
        found = sorted(path.relative_to(ROOT).as_posix() for path in ROOT.glob(pattern))
        if not found:
            print(f"{pattern}: no program matches it", file=sys.stderr)
            return 1
        grammar_programs += found

    checks = {
        "verify_programs.py": ["--compiler", arguments.compiler],
        "verify_errors.py": ["--compiler", arguments.compiler],
        "verify_grammar.py": grammar_programs,
    }
    failed = []
    for script, script_arguments in checks.items():
        # What the script prints comes after the name of the check, also when it is not a console.
        print(f"== {script}", flush=True)
        completed = subprocess.run(
            [sys.executable, str(ROOT / "scripts" / script)] + script_arguments, cwd=ROOT)
        if completed.returncode != 0:
            failed.append(script)

    if failed:
        print(f"failed: {', '.join(failed)}", file=sys.stderr)
        return 1
    print("Every check passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
