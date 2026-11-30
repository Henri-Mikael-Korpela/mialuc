// The shifts, which move the bits of an integer by a count of places. The result has the type of
// the integer that is shifted, and the count is an integer of any type. A bit that is moved past
// the highest one is lost, and a count as large as the width of the type gives 0. The exit code of
// the program is the number of results that are wrong, 0.

package shift_operators

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...

/// Prints a line with the number, and counts it as wrong when it is not what was expected.
check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

// `<<` moves the bits toward the highest one.

/// Constants that are worked out when the program is compiled.
KILOBYTE :: 1 << 10
NEGATIVE :: -1 << 4
ONE : U32 : 1

shift_left :: proc(number: Int, count: Int) Int ->
    return number << count

shift_left_i32 :: proc(number: I32, count: Int) Int ->
    return cast(Int)(number << count)

shift_left_u32 :: proc(number: U32, count: Int) Int ->
    return cast(Int)(number << count)

shift_left_u64 :: proc(number: U64, count: U64) Int ->
    return cast(Int)(number << count)

shift_left_byte :: proc(number: Byte, count: Int) Int ->
    return cast(Int)(number << count)

/// The count is of any integer type.
shift_left_by_byte :: proc(number: Int, count: Byte) Int ->
    return number << count

/// An untyped number that is shifted by a count that is not a constant is an `Int`.
bit :: proc(position: Int) Int ->
    return 1 << position

/// A shift of a `U32` starts from a value of the type.
bit_u32 :: proc(position: Int) Int ->
    return cast(Int)(ONE << position)

/// `<<` binds tighter than `-`: this is `(1 << n) - 1`, the number whose lowest `n` bits are set.
low_bits :: proc(n: Int) Int ->
    return 1 << n - 1

/// And tighter than `+`: this is `a + (b << c)`.
add_of_shift :: proc(a: Int, b: Int, c: Int) Int ->
    return a + b << c

/// It is on a level with `*`, from the left: this is `(a << b) * c`.
shift_then_multiply :: proc(a: Int, b: Int, c: Int) Int ->
    return a << b * c

check_shift_left :: proc() Int ->
    wrong := 0
    wrong += check("1 << 4 is %lld", shift_left(1, 4), 16)
    wrong += check("5 << 0 is %lld", shift_left(5, 0), 5)
    wrong += check("-1 << 4 is %lld", shift_left(-1, 4), -16)
    wrong += check("1 << 63 is %lld", shift_left(1, 63), -9223372036854775807 - 1)
    wrong += check("1 << 64 is %lld", shift_left(1, 64), 0)
    wrong += check("3 << 1000 is %lld", shift_left(3, 1000), 0)
    wrong += check("the I32 1 << 31 is %lld", shift_left_i32(1, 31), -2147483648)
    wrong += check("the I32 -1 << 1 is %lld", shift_left_i32(-1, 1), -2)
    wrong += check("the I32 1 << 32 is %lld", shift_left_i32(1, 32), 0)
    wrong += check("the U32 0x80000001 << 1 is %lld", shift_left_u32(0x8000_0001, 1), 2)
    wrong += check("the U32 1 << 32 is %lld", shift_left_u32(1, 32), 0)
    wrong += check("the U64 3 << 2 is %lld", shift_left_u64(3, 2), 12)
    wrong += check("the U64 3 << 64 is %lld", shift_left_u64(3, 64), 0)
    wrong += check("the U64 3 << the largest U64 is %lld", shift_left_u64(3, cast(U64)(0 - 1)), 0)
    wrong += check("the Byte 0x81 << 1 is %lld", shift_left_byte(0x81, 1), 2)
    wrong += check("the Byte 1 << 7 is %lld", shift_left_byte(1, 7), 128)
    wrong += check("the Byte 1 << 8 is %lld", shift_left_byte(1, 8), 0)
    wrong += check("1 << the Byte 20 is %lld", shift_left_by_byte(1, 20), 1048576)
    wrong += check("bit 40 is %lld", bit(40), 1099511627776)
    wrong += check("bit 31 of a U32 is %lld", bit_u32(31), 2147483648)
    wrong += check("the constant 1 << 10 is %lld", KILOBYTE, 1024)
    wrong += check("the constant -1 << 4 is %lld", NEGATIVE, -16)
    wrong += check("1 << 4 - 1 is %lld", low_bits(4), 15)
    wrong += check("1 + 2 << 3 is %lld", add_of_shift(1, 2, 3), 17)
    wrong += check("1 << 2 * 3 is %lld", shift_then_multiply(1, 2, 3), 12)
    return wrong

// `>>` moves the bits toward the lowest one. A signed number keeps its sign, and an unsigned one
// takes zeros at the top.

HALF :: 1024 >> 1
NEGATIVE_HALF :: -7 >> 1

shift_right :: proc(number: Int, count: Int) Int ->
    return number >> count

shift_right_i32 :: proc(number: I32, count: Int) Int ->
    return cast(Int)(number >> count)

shift_right_u32 :: proc(number: U32, count: Int) Int ->
    return cast(Int)(number >> count)

shift_right_u64 :: proc(number: U64, count: U64) Int ->
    return cast(Int)(number >> count)

shift_right_byte :: proc(number: Byte, count: Int) Int ->
    return cast(Int)(number >> count)

/// `>>` binds tighter than `+`: this is `a + (b >> c)`.
add_of_right_shift :: proc(a: Int, b: Int, c: Int) Int ->
    return a + b >> c

check_shift_right :: proc() Int ->
    wrong := 0
    wrong += check("16 >> 2 is %lld", shift_right(16, 2), 4)
    wrong += check("-8 >> 1 is %lld", shift_right(-8, 1), -4)
    wrong += check("-7 >> 1 is %lld", shift_right(-7, 1), -4)
    wrong += check("7 >> 64 is %lld", shift_right(7, 64), 0)
    wrong += check("-7 >> 64 is %lld", shift_right(-7, 64), -1)
    wrong += check("-7 >> 1000 is %lld", shift_right(-7, 1000), -1)
    wrong += check("the I32 -2147483648 >> 31 is %lld", shift_right_i32(-2147483648, 31), -1)
    wrong += check("the I32 -16 >> 2 is %lld", shift_right_i32(-16, 2), -4)
    wrong += check("the I32 -16 >> 32 is %lld", shift_right_i32(-16, 32), -1)
    wrong += check("the I32 16 >> 100 is %lld", shift_right_i32(16, 100), 0)
    wrong += check("the U32 0x80000000 >> 31 is %lld", shift_right_u32(0x8000_0000, 31), 1)
    wrong += check("the U32 0xFFFFFFFF >> 32 is %lld", shift_right_u32(0xFFFF_FFFF, 32), 0)
    wrong += check("the U64 with every bit set >> 60 is %lld", shift_right_u64(cast(U64)(0 - 1), 60), 15)
    wrong += check("the U64 12 >> 64 is %lld", shift_right_u64(12, 64), 0)
    wrong += check("the Byte 0x81 >> 1 is %lld", shift_right_byte(0x81, 1), 64)
    wrong += check("the Byte 0xFF >> 8 is %lld", shift_right_byte(0xFF, 8), 0)
    wrong += check("the constant 1024 >> 1 is %lld", HALF, 512)
    wrong += check("the constant -7 >> 1 is %lld", NEGATIVE_HALF, -4)
    wrong += check("1 + 32 >> 3 is %lld", add_of_right_shift(1, 32, 3), 5)
    return wrong

// Hashes and random numbers of 32 bits, which multiply, `~` and the shifts of a `U32` make. The
// results are the ones that other languages give for the same steps.

FNV_PRIME : U32 : 16777619
FNV_START : U32 : 2166136261
MIX_FIRST : U32 : 0x85EBCA6B
MIX_SECOND : U32 : 0xC2B2AE35

/// The next number of the generator that is called xorshift32.
next_random :: proc(state: U32) U32 ->
    x := state ~ (state << 13)
    x = x ~ (x >> 17)
    return x ~ (x << 5)

/// The hash FNV-1a of 32 bits.
hash_bytes :: proc(bytes: []Byte) U32 ->
    hash := FNV_START
    for value in bytes ->
        hash = (hash ~ cast(U32)value) * FNV_PRIME
    return hash

/// The last step of the hash MurmurHash3, which mixes the bits of a number.
mix :: proc(number: U32) U32 ->
    x := number ~ (number >> 16)
    x = x * MIX_FIRST
    x = x ~ (x >> 13)
    x = x * MIX_SECOND
    return x ~ (x >> 16)

check_hashes :: proc() Int ->
    wrong := 0
    state : U32 = 2463534242
    for i in 0..<5 ->
        state = next_random(state)
    wrong += check("the fifth random number is %lld", cast(Int)state, 3532304609)
    // The bytes of mialu.
    name := [5]Byte { 109, 105, 97, 108, 117 }
    wrong += check("the hash of mialu is %lld", cast(Int)hash_bytes(name[:]), 1502262065)
    wrong += check("1 mixed is %lld", cast(Int)mix(1), 1364076727)
    wrong += check("12345 mixed is %lld", cast(Int)mix(12345), 1011272156)
    return wrong

main :: proc() Int ->
    wrong := 0
    wrong += check_shift_left()
    wrong += check_shift_right()
    wrong += check_hashes()
    return wrong
