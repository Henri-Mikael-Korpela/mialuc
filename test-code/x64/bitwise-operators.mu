// The bitwise operators, which work on the bits of two integers of one type, or of two members of
// one enum, whose result has their type. A signed integer is the bits of its two's complement, so
// -1 has every bit set. The exit code of the program is the number of results that are wrong, 0.

package bitwise_operators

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

/// What a user may do with a file. The numbers of the members are 0, 1, 2, 3 and 4, so each of
/// READ, WRITE and EXECUTE has one bit of its own, and READ_WRITE has the bits of two of them.
Permission :: enum Int ->
    NOTHING
    READ
    WRITE
    READ_WRITE
    EXECUTE

/// 1 for the permission that is wanted and 0 for any other.
is_permission :: proc(permission: Permission, wanted: Permission) Int ->
    if permission == wanted ->
        return 1
    return 0

// `|` has the bits that are set in either operand.

/// A constant that is worked out when the program is compiled.
FLAGS :: 0x0F | 0x30

/// A constant of a type has the operators of the type.
HIGH_BIT : Byte : 0x80
HIGH_AND_LOW : Byte : HIGH_BIT | 1

or_int :: proc(a: Int, b: Int) Int ->
    return a | b

or_i32 :: proc(a: I32, b: I32) Int ->
    return cast(Int)(a | b)

or_i64 :: proc(a: I64, b: I64) Int ->
    return cast(Int)(a | b)

or_u32 :: proc(a: U32, b: U32) Int ->
    return cast(Int)(a | b)

or_u64 :: proc(a: U64, b: U64) Int ->
    return cast(Int)(a | b)

/// An untyped number is a `Byte` next to one.
or_byte :: proc(a: Byte, b: Byte) Int ->
    return cast(Int)(a | b | 0x40)

or_permission :: proc(a: Permission, b: Permission) Permission ->
    return a | b

/// A member that is written with a dot only is of the enum of the other operand.
with_write :: proc(permission: Permission) Permission ->
    return .WRITE | permission

/// `|` binds like `+` and `-`, from the left: this is `(a | b) + c`.
or_then_add :: proc(a: Int, b: Int, c: Int) Int ->
    return a | b + c

/// `*` binds tighter: this is `a | (b * c)`.
or_and_multiply :: proc(a: Int, b: Int, c: Int) Int ->
    return a | b * c

/// A comparison binds looser: this is `(a | b) == c`.
or_is :: proc(a: Int, b: Int, c: Int) Int ->
    if a | b == c ->
        return 1
    return 0

check_or :: proc() Int ->
    wrong := 0
    wrong += check("12 | 10 is %lld", or_int(12, 10), 14)
    wrong += check("-8 | 3 is %lld", or_int(-8, 3), -5)
    wrong += check("the I32 -2147483647 | 6 is %lld", or_i32(-2147483647, 6), -2147483641)
    wrong += check("the I64 -1 | 5 is %lld", or_i64(-1, 5), -1)
    wrong += check("the U32 0xF0000000 | 15 is %lld", or_u32(0xF0000000, 15), 4026531855)
    wrong += check("the U64 0x7000000000000000 | 1 is %lld", or_u64(0x7000_0000_0000_0000, 1), 0x7000_0000_0000_0001)
    wrong += check("the Byte 0x80 | 1 | 0x40 is %lld", or_byte(0x80, 1), 0xC1)
    wrong += check("READ | WRITE is READ_WRITE: %lld", is_permission(or_permission(.READ, .WRITE), .READ_WRITE), 1)
    wrong += check("READ | READ is READ: %lld", is_permission(or_permission(.READ, .READ), .READ), 1)
    wrong += check("EXECUTE with .WRITE is not EXECUTE: %lld", is_permission(with_write(.EXECUTE), .EXECUTE), 0)
    wrong += check("the constant 0x0F | 0x30 is %lld", FLAGS, 63)
    wrong += check("the constant Byte 0x80 | 1 is %lld", cast(Int)HIGH_AND_LOW, 129)
    wrong += check("6 | 1 + 1 is %lld", or_then_add(6, 1, 1), 8)
    wrong += check("1 | 2 * 4 is %lld", or_and_multiply(1, 2, 4), 9)
    wrong += check("1 | 2 == 3 is %lld", or_is(1, 2, 3), 1)
    return wrong

main :: proc() Int ->
    wrong := 0
    wrong += check_or()
    return wrong
