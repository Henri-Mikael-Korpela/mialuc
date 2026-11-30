# Getting Started

This document explains how to get the Mialu compiler and how to build and run Mialu programs. The steps depend on the operating system, so each platform has a section of its own:

- [Windows](#windows): build the compiler yourself and use all of its targets.
- [Linux and other operating systems](#linux-and-other-operating-systems): try the language in the playground, which runs in Docker. On Windows the playground does not need Docker, see [Playground](playground.md).

See the [language specification](mialu-programming-language.md) for the language itself.

## Windows

Windows is the only operating system that the compiler is built on locally for now. It is also the only one that can build and run programs for the `x64-win32` target.

### Prerequisites

Windows 10 x64 has been used as the primary operating system. It is required for building and running Mialu code locally as `x64-win32` target. Windows 11 x64 should work but this is untested.

- [MinGW-w64](https://github.com/niXman/mingw-builds-binaries/releases) GCC, with `mingw32-make`, on the `PATH`.
    - For compiling the C99 source of the compiler.
    - Tested with GCC 16.2.0 (MinGW-Builds, `x86_64-win32-seh`), GNU Make 4.4.1.
- [CMake](https://cmake.org/download/) 3.20 or newer, on the `PATH`.
    - For generating the build files.
    - Tested with CMake 4.4.4.

The following are optional:

- [Python](https://www.python.org/downloads/) 3
    - For running the [tests](tooling.md#tests), `scripts/verify.py` and the scripts that it runs, and `scripts/update_language_spec_table_of_contents.py`. See [Tooling](tooling.md).
    - No dependencies, the standard library is enough.
    - Tested with Python 3.11.9.
- [Node.js](https://nodejs.org/) 18 or newer, on the `PATH`.
    - For running the WebAssembly programs of the [tests](tooling.md#tests), and the test of the language server.
    - Tested with Node.js 24.22.1.
- [VS Code](https://code.visualstudio.com/)
    - For Mialu programming language editor support, which includes syntax highlighting. See the [README of the extension](../editors/vscode/README.md).
- gdb 14 or newer with Python, which [MinGW-w64](https://github.com/niXman/mingw-builds-binaries/releases) has.
    - For debugging programs that are built with `--debug`, also in VS Code with the [debug extension](../editors/vscode-debug/README.md). See [Debugging](mialu-cli.md#debugging).
    - Tested with GDB 17.2.
- Windows PowerShell 5.1
    - For running `build-wasm.ps1` and `scripts/install_vscode_extension.ps1`.
    - Tested with PowerShell 5.1.19041.6456.
- [Docker Desktop](https://docs.docker.com/desktop/setup/install/windows-install/)
    - For running the [playground](playground.md) in a container. It is not needed to run it on Windows: `build/mialudoc.exe` is built with the compiler and serves the playground and the documentation, which is the recommended way, see [Playground](playground.md#launching-the-playground-on-windows).
    - Tested with Docker 29.8.1.

The compiler has no libraries to install: it only uses the C standard library, and the Windows API in [src/process.c](../src/process.c) to run the programs of `run`. The `x64-win32` target writes executables that need nothing but Windows, and the `wasm` and `wat` targets need nothing besides the compiler.

### Building the compiler

In the root of the repository:

```
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_C_COMPILER=gcc
cmake --build build
```

This writes `build/mialuc.exe`.

The build also compiles the sources of the compiler the way that the release workflow does, as a Release build with the assertions off and the optimizer on, and treats its warnings as errors too. A variable that only an `assert` reads is unused when the assert is gone, and the workflow would stop on it, so the build finds it before it is pushed. That compile only checks and is not part of the program. A Release build, `-DCMAKE_BUILD_TYPE=Release`, has no extra check, as it is the same compile.

### Building mialudoc

mialudoc is the server of the documentation and the [playground](playground.md). It is a program in Mialu, [src/mialudoc/mialudoc.mu](../src/mialudoc/mialudoc.mu), so it is built by the compiler and not by the C compiler, for the `x64-win32` target, and it needs nothing else than Windows to run. It uses the standard library of the project, which the compiler finds in `src/mialu-std` when it is built from the sources, and in `lib` next to it in a [release](releasing.md).

The build of the compiler above builds it too, as the target `mialudoc`, after `mialuc`, and again when its source or a file of the standard library changes. It writes `build/mialudoc.exe`. To build only it, or to build it again:

```
cmake --build build --target mialudoc
```

To build it without CMake, with a compiler that is already built:

```
build/mialuc.exe build --target x64-win32 -o build/mialudoc.exe src/mialudoc/mialudoc.mu
```

`-DMIALU_BUILD_MIALUDOC=OFF` when CMake is configured leaves it out, which is for a build that cannot run the compiler it makes, such as the one of the [Dockerfile](../Dockerfile), where mialudoc is built by a compiler for Linux. A new version of the compiler does not build it again by itself outside of CMake, so build it again after a change to the compiler that changes what it makes.

Run it from the root of the repository, `build/mialudoc.exe`, and open http://localhost:8080/. It needs `build/mialuc.exe` of the directory that it shows for the playground. See [Playground](playground.md#launching-the-playground-on-windows) for its port, directory and address, and for what it serves.

### Building and running programs

After a successful compiler build, you can run a Mialu source file directly:

```
build/mialuc.exe run <source file>
```

Or build it to an executable file, a WebAssembly module (`.wasm`) or WebAssembly text (`.wat`):

```
build/mialuc.exe build --target x64-win32 -o <output file> <source file>
build/mialuc.exe build --target wasm -o <output file> <source file>
build/mialuc.exe build --target wat -o <output file> <source file>
```

See [test-code/x64](../test-code/x64) and [test-code/wasm](../test-code/wasm) for programs of the targets, [build-wasm.ps1](../build-wasm.ps1) for examples, and [Playground](playground.md) for trying the WebAssembly in the browser, which is `build/mialudoc.exe` of the build, a server that also shows these documents as pages. All the commands, including `dump-ast`, `dump-asm`, `dump-outline`, `dump-struct-sizes` and `dump-types`, which show what the compiler makes of a source file, are in [mialuc](mialu-cli.md).

## Linux and other operating systems

The compiler is not built locally on these systems for now, and the `x64-win32` target is for Windows only. If you don't need to build the compiler yourself and you just want to try stuff out, you can use the [playground](playground.md) for testing the language. You can run it via Docker Compose in the browser. The Docker image builds the compiler and mialudoc, the server of the playground, which is a program for Windows that the container runs with Wine, see the [Dockerfile](../Dockerfile), which is how the `wasm` and `wat` targets are used outside of Windows for now.

### Prerequisites

- [Docker Engine](https://docs.docker.com/engine/install/) with the Compose plugin on Linux.
    - Tested with Docker 29.8.1 (on Windows, as Docker Desktop).
- A web browser that supports WebAssembly (Wasm).

Other operating systems that can run Docker, such as macOS, should work but this is untested.

### Running the playground

In the root of the repository:

```
docker compose up --build
```

If your user is not in the `docker` group, put `sudo` before the command. Then open http://localhost:8008/tools/playground, and see the documents of the project at http://localhost:8008/. See [Playground](playground.md) for how to use it.
