# Mialu Standard Library

The standard library of Mialu is source code: a few files of Mialu that the compiler reads when a program imports them, and that are part of the program that is built. It is small on purpose, and it is as thin as the system under it: most procedures take the memory that they need from their caller, and the ones that allocate, such as those of `Str_Builder` and [maps](mialu-programming-language.md#maps), say so, and nothing is shared between threads unless the caller shares it. What the library does not have yet is written in the program that needs it, and the missing features are noted there, see the comments at the start of [mialudoc.mu](../src/mialudoc/mialudoc.mu) for a program that has many of them.

## Programming conventions

- Each constant and procedure should be in alphabetical order unless proper compilation necessitates a different order.

## Using the library

A program imports a file of the library with the vendor `mu` and the name of the file, and uses its definitions with the name of their package, which is `mu` for every file of the library, see [Imports](mialu-programming-language.md#imports) and [Packages](mialu-programming-language.md#packages):

```
package program

import "mu:filesystem"

main :: proc() Int ->
    buffer := [64]Byte { .. = 0 }
    wide_path := [128]Byte { .. = 0 }
    count, error := mu.file_read_all("data.txt", wide_path, buffer)
    if error not= .NONE ->
        return 1
    return count
```

A file of the library that imports another one uses its definitions with their plain names, since both are of the package `mu`, see [Files of a library](mialu-programming-language.md#files-of-a-library). So `strings.mu` calls `utf8_length`, and not `mu.utf8_length`.

A procedure of the library that takes memory takes an array slice, so a whole [array](mialu-programming-language.md#passing-arrays-to-procedures) is given to it by its name, as `buffer` and `wide_path` above, and a part of one as a slice, such as `buffer[0:count]`.

The definitions of an imported file are all part of the program, whether it calls them or not, so a file that uses the system, such as `filesystem` and `process`, which are for Windows, does not build for the WebAssembly targets. `allocator`, `encoding`, `map`, `slices`, `strings`, `unicode` and `version` only use the language itself, and so they work on every target. So does `math`, except for its functions that are the ones of the C library: the WebAssembly targets leave them out of the module, and a program for them that uses one is an error.

The files are in the directory [src/mialu-std](../src/mialu-std) of the project, which a compiler that is built from the project reads, and in the directory `lib` next to `mialuc.exe` in a [release](releasing.md), which is looked in first. A file that is in neither is an error that says where it looked. See [Standard library](mialu-programming-language.md#standard-library) in the specification.

| File | Imported as | Targets | What it is for |
|---|---|---|---|
| [allocator.mu](../src/mialu-std/allocator.mu) | `import "mu:allocator"` | all | Allocators: an arena, which gives out pieces of memory that the program gives it and gives them back all at once, and a general purpose allocator. |
| [map.mu](../src/mialu-std/map.mu) | none, a program that uses `map` has it | all | The hash table of the built-in [maps](mialu-programming-language.md#maps). |
| [json.mu](../src/mialu-std/json.mu) | `import "mu:json"` | all | Experimental and unfinished: writing a struct as JSON. Its procedures can still change. |
| [math.mu](../src/mialu-std/math.mu) | `import "mu:math"` | all, the functions of the C library `x64-win32` | The smaller and the larger of two numbers, a number held between two others, other helpers of numbers, functions of floating-point numbers, and constants of angles. |
| [slices.mu](../src/mialu-std/slices.mu) | `import "mu:slices"` | all | Searching the elements of an array slice of any type, such as the bytes of a text. |
| [encoding.mu](../src/mialu-std/encoding.mu) | `import "mu:encoding"` | all | How characters are written as bytes: `mu.utf8_length(character: Rune) Int` gives the number of bytes that the UTF-8 of a character takes, and `mu.utf8_decode(bytes: []Byte) (Str, Bool)` gives the `Str` of bytes, without a copy, and whether they are valid UTF-8. |
| [strings.mu](../src/mialu-std/strings.mu) | `import "mu:strings"` | all | Making texts: building one a part at a time, searching, splitting and lowercasing. |
| [unicode.mu](../src/mialu-std/unicode.mu) | `import "mu:unicode"` | all | The lowercase letters of the characters of Unicode. |
| [version.mu](../src/mialu-std/version.mu) | `import "mu:version"` | all | Whether a text is a version of the form `MAJOR.MINOR.PATCH`. |
| [filesystem.mu](../src/mialu-std/filesystem.mu) | `import "mu:filesystem"` | `x64-win32` | Files: opening, reading, writing and closing them, the standard input, and finding an entry of a directory by its name. |
| [net.mu](../src/mialu-std/net.mu) | `import "mu:net"` | `x64-win32` | TCP sockets over IPv4: listening on a port, accepting connections, and receiving and sending bytes. |
| [process.mu](../src/mialu-std/process.mu) | `import "mu:process"` | `x64-win32` | The command line that the program was started with. |

## allocator

An allocator gives out memory in pieces. It does not own the memory: the program gives it a buffer, an array slice of bytes that it made, such as with [`make`](mialu-programming-language.md#make), or that is an array of a procedure, and gives the buffer back itself, after nothing uses the allocator any more. An allocator has no constructor and no destructor: it is a struct, made with a struct literal.

`Arena_Allocator` is built in, so it is written without `mu.` and needs no import, because the [context](mialu-programming-language.md#the-context) of every procedure can use one. It is an arena: it gives out its memory from the start to the end, one piece after the other, at multiples of `ARENA_ALIGNMENT_BYTES`, which is 8, so that a piece can hold values of any type when the memory starts at such a multiple, as what `make` makes does. It never gives back one piece, only all of them at once, so giving out a piece is a few instructions, and nothing needs to remember the pieces. That suits memory that lives as long as one task, such as the answer to one request.

| Field | What it is |
|---|---|
| `memory: []Byte` | The memory that the pieces are given out of. |
| `used: Int` | How many bytes of the memory are given out, which is 0 for an arena that has given out nothing. |

| Procedure | What it does |
|---|---|
| `arena_allocate(arena: ^Arena_Allocator, size: Int) ([]Byte, Bool)` | Gives out `size` bytes, which are zero, and whether there was room for them. When there is none, or `size` is below zero, the bytes are none and the arena is as it was. |
| `arena_reset(arena: ^Arena_Allocator)` | Gives back everything that the arena gave out, which must not be used any more. |
| `arena_remaining(arena: ^Arena_Allocator) Int` | Gives the number of bytes that the arena can still give out in one piece. |
| `arena_aligned(offset: Int) Int` | Gives `offset` rounded up to a multiple of `ARENA_ALIGNMENT_BYTES`. |

```
import "mu:allocator"

answer :: proc() Int ->
    memory := make([]Byte, 4096)
    defer destroy(memory)
    arena := Arena_Allocator { memory = memory, used = 0 }
    line, is_given := mu.arena_allocate(@arena, 80)
    if not is_given ->
        return 1
    line[0] = 72
    return 0
```

`General_Purpose_Allocator` is built in as well. It has no memory of its own: each piece is memory that the system gives when it is asked for, as `malloc` of C does, so nothing needs to be set aside for it, and it grows as long as there is memory. Each piece is given back on its own with the built-in [`destroy`](mialu-programming-language.md#destroy), as with `free`, in any order. It is made with `General_Purpose_Allocator { allocation_count = 0 }`, and its one field, `allocation_count: Int`, counts the pieces that it has given out.

| Procedure | What it does |
|---|---|
| `general_purpose_allocate(allocator: ^General_Purpose_Allocator, size: Int) ([]Byte, Bool)` | Gives out `size` bytes, which are zero, and whether it could. A `size` below zero gives no bytes and `false`, and memory that the system does not give stops the program, as [`make`](mialu-programming-language.md#make) does. |

```
import "mu:allocator"

answer :: proc() Int ->
    allocator := General_Purpose_Allocator { allocation_count = 0 }
    line, is_given := mu.general_purpose_allocate(@allocator, 80)
    defer destroy(line)
    if not is_given ->
        return 1
    return length_of(line)
```

`Allocator` is built in too, and it is what `context.allocator` points to, and what every allocator starts with: the procedures `allocate` and `deallocate`. A pointer to an `Arena_Allocator`, a `General_Purpose_Allocator` or a struct of the program that starts with an `Allocator` is given as a `^Allocator`, see [The context](mialu-programming-language.md#the-context).

| Procedure | What it does |
|---|---|
| `allocate(allocator: ^Allocator, size: Int) ([]Byte, Bool)` | Gives out `size` bytes, which are zero, with the `allocate` of the allocator, and whether it could. An allocator that is `nil` gives no bytes and `false`. |
| `deallocate(allocator: ^Allocator, piece: []Byte)` | Gives back a piece that `allocate` of the same allocator gave out, with its `deallocate`. An arena keeps it until it is reset. |

```
import "mu:allocator"

answer :: proc() Int ->
    line, is_given := mu.allocate(context.allocator, 80)
    defer mu.deallocate(context.allocator, line)
    if not is_given ->
        return 1
    return length_of(line)
```

## math

`abs`, `min`, `max` and `clamp` are [procedure groups](mialu-programming-language.md#procedure-groups): each takes either `Int` values or `F64` values, and has a member for each, such as `min_int` and `min_f64`. These work on every target, and so do `floor_int`, `ceil_int`, `round_int`, `lerp` and `smoothstep`. `sin`, `cos`, `tan`, `atan`, `atan2`, `sqrt`, `exp` and `hypot` take and give `F64` values and are the functions of the C library of the same names, so they are for `x64-win32` only, as is `wrap_angle`, which calls them.

| Constant | What it is |
|---|---|
| `DEGREE` | Radians in a degree, so `90.0 * mu.DEGREE` is a quarter of a turn. |
| `HALF_PI` | Half of `PI`, a quarter of a turn in radians. |
| `PI` | Half a turn in radians. |
| `TAU` | A whole turn in radians. |

| Procedure | What it does |
|---|---|
| `abs(number: Int) Int` | Gives `number` without its sign. The smallest `Int` has no positive number, and comes back as it is. |
| `abs(number: F64) F64` | Gives `number` without its sign. |
| `min(a: Int, b: Int) Int` | Gives the smaller of `a` and `b`. |
| `max(a: Int, b: Int) Int` | Gives the larger of `a` and `b`. |
| `clamp(number: Int, lowest: Int, highest: Int) Int` | Gives `number`, or `lowest` when it is below it, or `highest` when it is above it. `lowest` is not above `highest`. |
| `min(a: F64, b: F64) F64` | As `min` of two `Int` values. |
| `max(a: F64, b: F64) F64` | As `max` of two `Int` values. |
| `clamp(number: F64, lowest: F64, highest: F64) F64` | As `clamp` of `Int` values. |
| `floor_int(number: F64) Int` | Gives the largest whole number that is not above `number`. `number` has to fit in an `Int`, as for `ceil_int` and `round_int`. |
| `ceil_int(number: F64) Int` | Gives the smallest whole number that is not below `number`. |
| `round_int(number: F64) Int` | Gives the nearest whole number, and the upper one of two that are as near, as `Math.round` of JavaScript does: 2.5 gives 3 and -2.5 gives -2. |
| `lerp(from: F64, to: F64, amount: F64) F64` | Gives the number that is the part `amount` of the way from `from` to `to`. An `amount` outside of 0.0 to 1.0 goes beyond them. |
| `smoothstep(low: F64, high: F64, number: F64) F64` | Gives 0.0 at `low` and below, 1.0 at `high` and above, and a smooth step between them. `low` is below `high`. |
| `sin(angle: F64) F64` | Gives the sine of `angle`, which is in radians. |
| `cos(angle: F64) F64` | Gives the cosine of `angle`, which is in radians. |
| `atan2(y: F64, x: F64) F64` | Gives the angle in radians, above -pi and not above pi, from the positive x axis to the point (`x`, `y`). |
| `sqrt(number: F64) F64` | Gives the square root of `number`, and a number that is not one for a negative `number`. |
| `exp(power: F64) F64` | Gives Euler's number raised to `power`. |
| `atan(ratio: F64) F64` | Gives the angle in radians, above -pi/2 and below pi/2, whose tangent is `ratio`. |
| `tan(angle: F64) F64` | Gives the tangent of `angle`, which is in radians. |
| `hypot(x: F64, y: F64) F64` | Gives the square root of `x`² + `y`², without the squares overflowing on the way. |
| `hypot(x: F64, y: F64, z: F64) F64` | Gives the square root of `x`² + `y`² + `z`², without the squares overflowing on the way. `hypot` is a group of `hypot2` and `hypot3`. |
| `wrap_angle(angle: F64) F64` | Gives the angle from -pi to pi that points the same way as `angle`, which is in radians. |

```
import "mu:math"

index := mu.clamp(position, 0, last_index_of(items))
```

## slices

Searching the elements of an array slice. The procedures are [polymorphic](mialu-programming-language.md#parametric-polymorphism): the type of the elements is deduced from the arguments, and each type that a program uses gets a copy of the procedure, as fast as one written for that type, so they work on every target. The elements are compared with `==`, so the type must have it.

| Procedure | What it does |
|---|---|
| `find_first_index_of(elements: []$T, target: T) Int` | Gives where the first element of `elements` that is `target` is, or -1 when there is none. |

```
import "mu:slices"

comma := mu.find_first_index_of(line, ',')
if comma >= 0 ->
    name := line[0:comma]
```

## strings

A `Str` is always valid UTF-8, so a `Str` that is made of bytes has to be checked, with `mu.utf8_decode` of `mu:encoding`. The procedures work on every target.

A `Str_Builder` makes a text a part at a time. `str_builder_make(allocator)` gives an empty one whose bytes are of `allocator`, such as `context.allocator`, `str_builder_destroy` gives them back, `str_builder_append_str` and `str_builder_append_rune` add to it, and `str_builder_to_str` gives the `Str` of its bytes, which is good until the next append. `str_builder_append_bool` adds `true` or `false`.

| Procedure | What it does |
|---|---|
| `str_builder_append_byte(builder: ^Str_Builder, value: Byte)` | Adds the byte to the builder as it is, which is not checked either. |
| `str_builder_append_bytes(builder: ^Str_Builder, bytes: []Byte)` | Adds the bytes to the builder as they are. They are not checked: `str_builder_to_str` gives an empty `Str` when the bytes of the builder are not valid UTF-8. |
| `str_builder_append_int(builder: ^Str_Builder, number: Int)` | Adds the decimal text of `number` to the builder, with a minus sign when it is negative. |
| `str_builder_append_json_string(builder: ^Str_Builder, text: Str)` | Adds `text` as a string of JSON, with its double quotes and escapes. |
| `str_find_first_substring(text: Str, substring: Str) (Str, Bool)` | Gives the slice of `text` from the first place where `substring` is to its end, and whether there is one. Nothing is copied. |
| `str_split_many(text: Str, separator: Str) []Str` | Gives the parts of `text` between the separators, also empty ones. The parts view `text`, and the slice of them is of `context.allocator`. |
| `str_split_once(text: Str, separator: Str) (Str, Str, Bool)` | Gives what is before and after the first `separator`, and whether there is one. Without one, or with an empty separator, it is `text`, `""` and `false`. Nothing is copied. |
| `str_is_lowercase_ascii(text: Str) Bool` | Whether `text` has no letter from `A` to `Z`. Other characters do not count. |
| `str_is_lowercase_unicode(text: Str) Bool` | Whether no character of `text` has a lowercase letter in Unicode. A text without letters is lowercase. |
| `str_to_lowercase_ascii(text: Str) (Str, Bool)` | Gives a copy of `text` with `A` to `Z` in lowercase, in memory of `context.allocator`, and whether there was memory. |
| `str_to_lowercase_unicode(text: Str) (Str, Bool)` | Gives a copy of `text` in lowercase by the simple mapping of Unicode, in memory of `context.allocator`, and whether there was memory. |
| `try_bytes_to_str_ascii(bytes: []Byte) (Str, Bool)` | Gives the `Str` of `bytes`, and whether it could be made: when a byte is 128 or more, which is not a character of the ASCII range, the `Str` is empty and the second value is `false`. |

```
import "mu:strings"

extension, is_ascii := mu.try_bytes_to_str_ascii(name[dot + 1:])
if is_ascii ->
    match extension ->
        case "html" ->
            return "text/html"
```

## unicode

| Procedure | What it does |
|---|---|
| `unicode_lowercase(code: Int) Int` | Gives the code point of the lowercase letter of a code point, or the code point itself. It is the simple mapping of Unicode 14.0.0. |

## version

The version of the compiler is written once, in the file `VERSION` of the project, as `MAJOR.MINOR.PATCH`, see [Releasing](releasing.md#versioning). This file is what the scripts of the project use to check it.

| Procedure | What it does |
|---|---|
| `is_version(text: Str) Bool` | Whether `text` is a version of the form `MAJOR.MINOR.PATCH`: three numbers with a dot between each two, each of one or more digits and with no zero at the start unless the number is only that, as semantic versioning says. |
| `is_version_part(part: Str) Bool` | Whether `part` is one such number. |

## filesystem

Access to the filesystem of the system, for Windows only for now. A `File` is the handle that the system gives, with no buffer of its own and no lock. Every procedure takes the memory that it needs from its caller: the system takes a path in UTF-16, so the procedures that open a file by its path take a `wide_path` buffer, which is made of `WIDE_PATH_BYTES_PER_BYTE`, 2, bytes for each byte of the path, and two more for the zero that ends it. It is not needed after the call, so it can be used again, or be on the stack.

### Types

| Type | What it is |
|---|---|
| `File` | An open file: the handle of the system, in its field `handle`. A file that is not open has the handle `INVALID_HANDLE_VALUE`, -1. A copy of it is the same file, so a file is closed once. |
| `File_Open_Mode` | How a file is opened: `READ` for an existing file, `WRITE` from its start, made when it is not there and emptied when it is, and `APPEND` at its end, made when it is not there. |
| `Directory_Entry` | What `find_entry_first` says of an entry of a directory: `is_directory`, and `size_bytes`, the size of a file. |
| `File_Error` | Why a procedure did not do what it was asked: `NONE` when it did, and `NOT_FOUND`, `ACCESS_DENIED`, `IN_USE`, `PATH_INVALID`, `BUFFER_TOO_SMALL`, `FILE_INVALID`, `END_OF_FILE` and `OTHER`. |

### Procedures

| Procedure | What it does |
|---|---|
| `file_open(path: Str, mode: File_Open_Mode, wide_path: []Byte) (File, File_Error)` | Opens the file at `path`, a path in UTF-8, in the mode. A file that is not open comes back with the error. Close the file with `file_close`. |
| `file_close(file: File) File_Error` | Closes the file. `FILE_INVALID` is the answer for a file that is not open. |
| `file_get_size_in_bytes(file: ^File) (I64, Bool)` | Gives the size of the open file in bytes, and whether the system could say it. The second value is `false`, and the size is 0, for a file that is not open, and when the system does not answer. The size is meant for a file of a disk: what the system gives for a pipe or a device is not the length of what can be read from it. |
| `file_standard_input() File` | The file that the program reads its input from: the console, or what the input was redirected from. It is not opened by the program and is not closed by it. |
| `file_read(file: File, buffer: []Byte) (Int, File_Error)` | Reads as many bytes as the system gives at once, at most as many as the buffer has, and gives how many. Zero bytes is the end of the file. A console gives a line at a time. |
| `file_read_all(path: Str, wide_path: []Byte, buffer: []Byte) (Int, File_Error)` | Opens the file, reads it until its end or until the buffer is full, closes it, and gives how many bytes it has. What is left of a file that is larger than the buffer is not read. |
| `file_read_line(file: File, buffer: []Byte) (Int, File_Error)` | Reads a line, without its end, and gives how long it is. A line feed ends it, and the carriage return before it is not part of it. A line that does not fit is cut where the buffer ends. At the end of the file it is `END_OF_FILE`. It reads a byte at a time, so it takes no byte of the next line, but it is slow for a large file. |
| `find_entry_first(directory_path: Str, target_entry: Str) (Directory_Entry, File_Error)` | Finds the entry that has the name `target_entry` in the directory, and says whether it is a directory and how big it is. It is the name of one entry and not a pattern: a `*` or a `?` in either text is `PATH_INVALID`, and an entry that is not there is `NOT_FOUND`. An empty directory is the current one. The path is made on the stack, up to `FIND_PATH_BYTES_MAX`, 1024, bytes. |
| `file_write(file: File, buffer: []Byte) (Int, File_Error)` | Writes as many bytes as the system takes at once, and gives how many. |
| `file_write_byte(file: File, value: Byte) File_Error` | Writes one byte. |
| `file_write_all(path: Str, wide_path: []Byte, buffer: []Byte) (Int, File_Error)` | Opens the file for writing, writes the whole buffer, and closes it. |

```
import "mu:filesystem"

read_first_line :: proc(path: Str, line: []Byte) Int ->
    wide_path := [512]Byte { .. = 0 }
    file, open_error := mu.file_open(path, .READ, wide_path)
    if open_error not= .NONE ->
        return -1
    defer mu.file_close(file)

    count, error := mu.file_read_line(file, line)
    if error not= .NONE ->
        return -1
    return count
```

The file has other definitions that are for its own procedures, such as the constants of the system and `file_error_from`, which gives the `File_Error` of the code that the system gives. They are public as everything is, but a program does not need them.

## net

TCP sockets over IPv4, for Windows only for now. A `Socket` is the handle that the system gives, with no buffer of its own and no lock, and nothing allocates. The structures that Winsock takes are made here, as bytes, so a program does not have to.

### Types

| Type | What it is |
|---|---|
| `Socket` | An open socket: the handle of the system, in its field `handle`. A socket that is not open has the handle `INVALID_SOCKET_VALUE`, -1. A copy of it is the same socket, so a socket is closed once. |
| `Net_Error` | Why a procedure did not do what it was asked: `NONE` when it did, and `ADDRESS_INVALID`, `ADDRESS_IN_USE`, `ACCESS_DENIED`, `START_FAILED`, `TIMED_OUT`, `CONNECTION_RESET`, `SOCKET_INVALID`, `TIMEOUT_INVALID` and `OTHER`. |

### Procedures

| Procedure | What it does |
|---|---|
| `net_listen(host: []Byte, port: Int, backlog: Int) (Socket, Net_Error)` | Makes the socket that listens on the port of the address, which is its 4 bytes, such as 127.0.0.1. At most `backlog` connections wait to be accepted. The address must be 4 bytes and the port from 1 to 65535, or it is `ADDRESS_INVALID`. Winsock is started by the first call. |
| `net_accept(listener: Socket) (Socket, Net_Error)` | Waits for a client to connect, and gives the socket that is connected to it. |
| `net_set_receive_timeout(connection: Socket, milliseconds: Int) Net_Error` | Sets how long a receive waits for the other end to send. After that long without a byte it is `TIMED_OUT`. Zero waits without end, and a negative time is `TIMEOUT_INVALID`. |
| `net_receive(connection: Socket, buffer: []Byte) (Int, Net_Error)` | Receives as many bytes as the system gives at once, at most as many as the buffer has, and gives how many. Zero bytes is that the other end closed the connection. |
| `net_send(connection: Socket, buffer: []Byte) (Int, Net_Error)` | Sends as many bytes as the system takes at once, and gives how many. |
| `net_send_all(connection: Socket, buffer: []Byte) Net_Error` | Sends the whole of the buffer, in as many parts as the system takes it in. |
| `net_close(connection: Socket) Net_Error` | Tells the other end that nothing more is sent, and closes the socket. `SOCKET_INVALID` is the answer for a socket that is not open. |

```
import "mu:net"

serve_once :: proc() ->
    local := [4]Byte { 127, 0, 0, 1 }
    listener, listen_error := mu.net_listen(local, 8080, 16)
    if listen_error == .NONE ->
        defer mu.net_close(listener)
        client, accept_error := mu.net_accept(listener)
        if accept_error == .NONE ->
            request := [1024]Byte { .. = 0 }
            count, receive_error := mu.net_receive(client, request)
            mu.net_send_all(client, request[0:count])
            mu.net_close(client)
```

## process

The program that is running, for Windows only for now.

| Procedure | What it does |
|---|---|
| `process_command_line(buffer: []Byte) Int` | Copies the command line of the program into the buffer, and gives how many bytes it has. It is the name of the program and its arguments, each one between double quotes when it has a space or a double quote, with a backslash before each double quote in it. A command line that is longer than the buffer is cut. |
| `process_arguments_start(command_line: []Byte) Int` | Where the arguments start in a command line that `process_command_line` made: after the name of the program and the spaces that follow it. It is the length of the command line when there are none. |

```
import "mu:process"

main :: proc() Int ->
    command_line := [512]Byte { .. = 0 }
    length := mu.process_command_line(command_line)
    arguments := command_line[mu.process_arguments_start(command_line[0:length]):length]
    return length_of(arguments)
```

## What the library does not have yet

The library has what the programs of the project needed, and no more. The programs that are written in Mialu, the [scripts](releasing.md) and `mialudoc`, show what is missing, and where it was needed they note it with `MISSING:` in a comment. The most needed are:

- The starting of a process, which `mialudoc` declares itself from the system.
- Sockets other than a TCP server over IPv4: connecting to a server, UDP, IPv6 and waiting on many sockets at once.
- Listing the files of a directory.
- Text: the text of a number with a fraction, and formatting several values into a text. Joining strings and the text of an `Int` while the program runs are done with a `Str_Builder`.
- Programs that run on something other than Windows.
