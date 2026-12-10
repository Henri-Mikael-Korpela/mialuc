// Numbers whose type says their size: `I8` and `U8` are 1 byte, `I16` and `U16` are 2, and `I32`,
// `U32` and `F32` are 4. The fields of a struct are laid out as C lays them out: each at the next
// place that is a multiple of its own alignment, so JavaScript can read them from the memory of the
// module with a `DataView`. Arithmetic wraps around at the size of the type.

package sized_integers

import foreign js "functions"

/// 12 bytes: `version` starts at 2, because it needs a place that 2 divides, and `length` at 4.
Header :: struct ->
    tag: U8
    version: U16
    length: U32
    offset: I16
    flags: I8

/// 3 bytes, with nothing between them.
Color :: struct ->
    red: U8
    green: U8
    blue: U8

foreign js ->
    /// Fills a header in from JavaScript.
    fill_header :: proc(header: ^Header) -> ...
    /// Returns the number that it is given, which can be too large for a `U8`.
    as_u8 :: proc(number: Int) U8 -> ...

wrap_add :: proc(a: I8, b: I8) I8 ->
    return a + b

wrap_multiply :: proc(a: U8, b: U8) U8 ->
    return a * b

wrap_divide :: proc(a: I16, b: I16) I16 ->
    return a / b

compound :: proc() Int ->
    unsigned : U8 = 0
    unsigned -= 1
    short : I16 = 32767
    short += 1
    shifted : I8 = 64
    return cast(Int)unsigned * 1000000 + cast(Int)(short >> 15) * 1000 + cast(Int)(shifted << 1)

/// The size of the header in the memory of the module is seen in where JavaScript writes.
read_header :: proc() Int ->
    headers := [2]Header { .. = Header { tag = 0, version = 0, length = 0, offset = 0, flags = 0 } }
    headers[1].flags = 5
    fill_header(@headers[0])
    wrong : Int = 0
    if cast(Int)headers[0].tag not= 1 ->
        wrong += 1
    if cast(Int)headers[0].version not= 515 ->
        wrong += 1
    if cast(Int)headers[0].length not= 4000000000 ->
        wrong += 1
    if cast(Int)headers[0].offset not= -2 ->
        wrong += 1
    if cast(Int)headers[0].flags not= -9 ->
        wrong += 1
    // The next header starts after the 12 bytes of the first, and is as it was.
    if cast(Int)headers[1].flags not= 5 ->
        wrong += 1
    return wrong

colors :: proc() Int ->
    values := [3]Color { .. = Color { red = 1, green = 2, blue = 3 } }
    values[1].green = 200
    blue := cast(Int)values[0].blue
    green := cast(Int)values[1].green
    return blue * 1000000 + green * 1000 + cast(Int)values[2].red

sum_of_shorts :: proc() Int ->
    values := [4]I16 { 1, -2, 3, -4 }
    total : I16 = 0
    for value in values ->
        total += value
    return cast(Int)total

equal_arrays :: proc() Bool ->
    first := [3]I16 { 5, -6, 7 }
    second := [3]I16 { 5, -6, 7 }
    return first == second

/// A global that is 2 bytes.
COUNTER #(static) : U16 = 65535

set :: proc(target: ^U16, number: U16) ->
    target^ = number

/// Writing through a pointer leaves the fields beside the one that is written.
through_pointers :: proc() Int ->
    header := Header { tag = 1, version = 0, length = 7, offset = 0, flags = 9 }
    set(@header.version, 65535)
    header.offset += -3
    COUNTER += 1
    list := [dynamic]I8
    append(@list, -1)
    append(@list, 5)
    tag := cast(Int)header.tag
    version := cast(Int)header.version
    length := cast(Int)header.length
    offset := cast(Int)header.offset
    flags := cast(Int)header.flags
    sum := cast(Int)(list[0] + list[1])
    return tag + version + length + offset + flags + sum + cast(Int)COUNTER

from_javascript :: proc(number: Int) Int ->
    return cast(Int)as_u8(number)

converted :: proc(number: Int) Int ->
    return cast(Int)int_to_i8(number)
