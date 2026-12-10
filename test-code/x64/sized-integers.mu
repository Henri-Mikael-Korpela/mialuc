// Numbers whose type says their size: `I8` and `U8` are 1 byte, `I16` and `U16` are 2, and `I32`,
// `U32` and `F32` are 4, in variables that are pointed at, fields, arrays and dynamic arrays. The
// fields of a struct are laid out as C lays them out: each at the next place that is a multiple of
// its own alignment, so there are bytes between two fields only where the alignment needs them.
// Arithmetic wraps around at the size of the type. The exit code of the program is the number of
// wrong results, 0.

package sized_integers

import foreign libc
import foreign ws2 "system:Ws2_32.lib"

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

Reading :: struct ->
    low: I16
    high: I16

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...
    // Copies the bytes of a header, so that the program can look at them.
    memcpy :: proc(target: ^Byte, source: ^Header, count: Int) -> ...
    // `%hd` writes the 2 bytes of an `I16`, and nothing beside them.
    sscanf :: proc(text: C_Str, format: C_Str, number: ^I16) I32 -> ...

foreign ws2 #(default_calling_convention("system")) ->
    htons :: proc(number: U16) U16 -> ...

/// A global that is 2 bytes.
COUNTER #(static) : U16 = 65535

check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

wrap_add :: proc(a: I8, b: I8) I8 ->
    return a + b

wrap_multiply :: proc(a: U8, b: U8) U8 ->
    return a * b

arithmetic :: proc() Int ->
    wrong : Int = 0
    wrong += check("127 + 1 as I8 is %lld", cast(Int)wrap_add(127, 1), -128)
    wrong += check("200 * 2 as U8 is %lld", cast(Int)wrap_multiply(200, 2), 144)

    unsigned : U8 = 0
    unsigned -= 1
    wrong += check("0 - 1 as U8 is %lld", cast(Int)unsigned, 255)

    short : I16 = 32767
    short += 1
    wrong += check("32767 + 1 as I16 is %lld", cast(Int)short, -32768)

    shifted : I8 = 64
    wrong += check("64 << 1 as I8 is %lld", cast(Int)(shifted << 1), -128)

    COUNTER += 1
    wrong += check("65535 + 1 as a global U16 is %lld", cast(Int)COUNTER, 0)

    // The built-in conversions trap when the number is not in the type.
    smallest := int_to_i8(-128)
    wrong += check("int_to_i8(-128) is %lld", cast(Int)smallest, -128)
    wrong += check("int_to_u16(65535) is %lld", cast(Int)int_to_u16(65535), 65535)
    return wrong

layout :: proc() Int ->
    wrong : Int = 0
    header := Header { tag = 1, version = 515, length = 67438087, offset = -2, flags = 9 }
    bytes := [12]Byte { .. = 0 }
    memcpy(@bytes[0], @header, length_of(bytes))
    // The numbers have their lowest byte first on x64.
    wrong += check("byte 0, the tag, is %lld", cast(Int)bytes[0], 1)
    wrong += check("byte 2, the low byte of the version, is %lld", cast(Int)bytes[2], 3)
    wrong += check("byte 3 is %lld", cast(Int)bytes[3], 2)
    wrong += check("byte 4, the low byte of the length, is %lld", cast(Int)bytes[4], 7)
    wrong += check("byte 7 is %lld", cast(Int)bytes[7], 4)
    wrong += check("byte 8, the low byte of the offset, is %lld", cast(Int)bytes[8], 254)
    wrong += check("byte 10, the flags, is %lld", cast(Int)bytes[10], 9)

    // Writing a field through a pointer leaves the fields beside it.
    version := @header.version
    version^ = 65535
    wrong += check("the tag is still %lld", cast(Int)header.tag, 1)
    wrong += check("the version is %lld", cast(Int)header.version, 65535)
    wrong += check("the length is still %lld", cast(Int)header.length, 67438087)
    header.offset += -3
    wrong += check("the offset is %lld", cast(Int)header.offset, -5)
    wrong += check("the flags are still %lld", cast(Int)header.flags, 9)
    return wrong

arrays :: proc() Int ->
    wrong : Int = 0
    colors := [3]Color { .. = Color { red = 1, green = 2, blue = 3 } }
    colors[1].green = 200
    wrong += check("colors[0].blue is %lld", cast(Int)colors[0].blue, 3)
    wrong += check("colors[1].green is %lld", cast(Int)colors[1].green, 200)
    wrong += check("colors[2].red is %lld", cast(Int)colors[2].red, 1)

    values := [4]I16 { 1, -2, 3, -4 }
    total : I16 = 0
    for value in values ->
        total += value
    wrong += check("the sum of the I16 values is %lld", cast(Int)total, -2)

    first := [2]I32 { 5, -6 }
    second := [2]I32 { 5, -6 }
    if first == second ->
        puts("two arrays of I32 are equal")
    else ->
        puts("two arrays of I32 are equal (wrong)")
        wrong += 1

    list := make([dynamic]I8, 0)
    defer destroy(list)
    append(@list, -1)
    append(@list, 5)
    wrong += check("list[0] + list[1] is %lld", cast(Int)(list[0] + list[1]), 4)
    return wrong

c :: proc() Int ->
    wrong : Int = 0
    reading := Reading { low = 0, high = 77 }
    sscanf("-300", "%hd", @reading.low)
    wrong += check("sscanf wrote %lld", cast(Int)reading.low, -300)
    wrong += check("and left %lld beside it", cast(Int)reading.high, 77)
    // `htons` swaps the 2 bytes of a number.
    wrong += check("htons(258) is %lld", cast(Int)htons(258), 513)
    return wrong

main :: proc() Int ->
    return arithmetic() + layout() + arrays() + c()
