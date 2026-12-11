# Tooling

Scripts that help to work on the language. They use only the Python standard library, so there is nothing to install besides [Python](https://www.python.org/downloads/) 3, except [Node.js](https://nodejs.org/), which the tests of the programs for WebAssembly run on. See [Getting Started](getting-started.md) for the versions that have been tested.

## Tests

To run every check of the project, with a compiler that is [built](getting-started.md#building-the-compiler):

```
python scripts/verify.py
```

It runs the [tests of the programs](#programs), the [tests of the errors](#errors) and the [check of the grammar](#grammar) against the programs of the project, all of them also after one failed, and exits with 0 when every check passes. `--compiler` says where the compiler is when it is not `build/mialuc.exe`. [The workflow of GitHub](../.github/workflows/verify.yml) builds the compiler and runs it on every push of a branch and on every pull request.

The check of the grammar takes the programs in `test-code/x64` and `test-code/wasm`, the standard library, the scripts and the examples. It leaves out `src/mialudoc/mialudoc.mu`, which nests blocks deeper than the [grammar](../grammar.ebnf) has rules for.

## Programs

The programs in `test-code/x64` and `test-code/wasm` show the features of the language: each is a file there, or a file `main.mu` in a folder below, which is a program of several [packages](mialu-programming-language.md#packages). Each has next to it a file with the suffix `.expected`, which has exactly what the program prints and, on the last line, its exit code. To build and run them all and compare:

```
python scripts/verify_programs.py
```

- A program of `test-code/x64` is built for `x64-win32` and run in an empty directory, with no input. The arguments of one that reads them are in the script.
- A program of `test-code/wasm` is built for `wasm` and run under Node with the JavaScript next to it, `.client.js`, and `.imports.js` when it has foreign procedures, by [run_wasm.js](../scripts/run_wasm.js), which runs the code as the [playground](playground.md) does.
- Each is also written as text, with `dump-asm` or the `wat` target, which must succeed. The text is not compared.

A new program needs its `.expected` file: write it with `--bless`, and read it before committing it, because whatever the program did is what the test then expects. `--bless` also writes the files again after a change of what a program does on purpose, and `git diff` shows what changed. The tests need Windows, which the programs of `x64-win32` run on, and Node on the `PATH`. The script exits with 0 when every program does what is expected, 1 when one does not, and 2 when the compiler or Node is not there.

## Grammar

[grammar.ebnf](../grammar.ebnf) describes what the compiler accepts, in EBNF that works on characters. To check that a source file matches it:

```
python scripts/verify_grammar.py test-code/wasm/main-function.mu
```

The script uses only the Python standard library, so there is nothing to install. It prints `OK`, or the line and column where the file stops matching and what the grammar expected there. It exits with 0 when every file matches, 1 when a file does not, and 2 when the grammar or the arguments are wrong.

## Errors

[Error codes](error-codes.md) lists every error that the compiler reports. The programs in `test-code/errors`, each with one error, and the output that the compiler must print for them, in the file next to them with the suffix `.expected`, test the errors. To run the test:

```
python scripts/verify_errors.py
```

The compiler must be built first, see [Getting Started](getting-started.md#building-the-compiler); `--compiler` says where it is when it is not `build/mialuc.exe`. The script checks the output of each program, that each program has the code that its name starts with, and that every code of the compiler has a program, or a reason in the script that it cannot have one. After a change of an error on purpose, `--bless` writes the new output to the `.expected` files, and `git diff` shows what changed. It uses only the Python standard library. It exits with 0 when everything is as expected, and 1 when it is not.

## Language specification

The table of contents of the [language specification](mialu-programming-language.md) is generated from its section titles. After adding or renaming a section, run:

```
python scripts/update_language_spec_table_of_contents.py
```

Add `--check` to only test whether it is up to date. The script uses only the Python standard library.

## Editor support

[editors/vscode](../editors/vscode) is a VS Code extension that highlights the comments, reserved words, types, operators, labels, attribute lists such as `#(static)` and `#(json_name("id"))`, literals and calls in `.mu` files. See its [README](../editors/vscode/README.md) for how to install it.

[editors/vscode-debug](../editors/vscode-debug) is a second VS Code extension, next to the first, that debugs Mialu programs with gdb: it builds a `.mu` file with `mialuc build --target x64-win32 --debug` and starts the debug adapter of gdb, so that breakpoints can be set in `.mu` files and the variables can be looked at. See its [README](../editors/vscode-debug/README.md). [editors/vscode-lsp](../editors/vscode-lsp) is a third VS Code extension, with a language server for Mialu, `server.js`, which speaks the Language Server Protocol over the standard input and output. It shows the size and the alignment of a struct above its definition, which it gets from `mialuc dump-struct-sizes`, the type of a name when the pointer rests on it, the values of constants and the implicit casts as inline hints, which it gets from `mialuc dump-types`, the outline of a file, which it gets from `mialuc dump-outline`, and the errors of the compiler. See its [README](../editors/vscode-lsp/README.md). `node --test editors/vscode-lsp/server.test.js` tests the server and needs [Node.js](https://nodejs.org/) 18 or newer. One script installs all three extensions.

## Releasing

Setting the version and releasing it are described in [Releasing](releasing.md).
