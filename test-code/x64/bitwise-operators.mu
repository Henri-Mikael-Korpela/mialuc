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

// `~` has the bits that are set in exactly one operand.

XOR_MASK :: 0xFF ~ 0x0F

xor_int :: proc(a: Int, b: Int) Int ->
    return a ~ b

xor_i32 :: proc(a: I32, b: I32) Int ->
    return cast(Int)(a ~ b)

xor_u32 :: proc(a: U32) Int ->
    return cast(Int)(a ~ 0xFFFF_FFFF)

xor_u64 :: proc(a: U64, b: U64) Int ->
    return cast(Int)(a ~ b)

/// Flips every bit of a byte.
xor_byte :: proc(a: Byte) Int ->
    return cast(Int)(a ~ 0xFF)

xor_permission :: proc(a: Permission, b: Permission) Permission ->
    return a ~ b

/// Two values are swapped with three of them.
swapped :: proc(a: Int, b: Int) Int ->
    first := a
    second := b
    first = first ~ second
    second = first ~ second
    first = first ~ second
    return first * 1000 + second

/// `~` and `|` are on one level, from the left: this is `(a ~ b) | c`.
xor_then_or :: proc(a: Int, b: Int, c: Int) Int ->
    return a ~ b | c

check_xor :: proc() Int ->
    wrong := 0
    wrong += check("12 ~ 10 is %lld", xor_int(12, 10), 6)
    wrong += check("-1 ~ 5 is %lld", xor_int(-1, 5), -6)
    wrong += check("the I32 -2147483647 ~ -1 is %lld", xor_i32(-2147483647, -1), 2147483646)
    wrong += check("the U32 0x0F0F with every bit flipped is %lld", xor_u32(0x0F0F), 4294963440)
    wrong += check("the U64 255 ~ 15 is %lld", xor_u64(255, 15), 240)
    wrong += check("the Byte 0x0F with every bit flipped is %lld", xor_byte(0x0F), 240)
    wrong += check("READ_WRITE ~ WRITE is READ: %lld", is_permission(xor_permission(.READ_WRITE, .WRITE), .READ), 1)
    wrong += check("the constant 0xFF ~ 0x0F is %lld", XOR_MASK, 240)
    wrong += check("3 and 9 swapped are %lld", swapped(3, 9), 9003)
    wrong += check("5 ~ 3 | 1 is %lld", xor_then_or(5, 3, 1), 7)
    return wrong

// `&` has the bits that are set in both operands.

AND_MASK :: 0xFF & 0x3C

and_int :: proc(a: Int, b: Int) Int ->
    return a & b

and_i32 :: proc(a: I32, b: I32) Int ->
    return cast(Int)(a & b)

and_u32 :: proc(a: U32) Int ->
    return cast(Int)(a & 0xFFFF_0000)

and_u64 :: proc(a: U64, b: U64) Int ->
    return cast(Int)(a & b)

and_byte :: proc(a: Byte) Int ->
    return cast(Int)(a & 0x0F)

and_permission :: proc(a: Permission, b: Permission) Permission ->
    return a & b

/// Whether the permission has every bit of the one that is wanted.
allows :: proc(permission: Permission, wanted: Permission) Int ->
    if permission & wanted == wanted ->
        return 1
    return 0

/// `&` binds tighter than `|`: this is `a | (b & c)`.
or_of_and :: proc(a: Int, b: Int, c: Int) Int ->
    return a | b & c

/// And tighter than `+`: this is `a + (b & c)`.
add_of_and :: proc(a: Int, b: Int, c: Int) Int ->
    return a + b & c

/// It is on a level with `*`, from the left: this is `(a & b) * c`.
and_then_multiply :: proc(a: Int, b: Int, c: Int) Int ->
    return a & b * c

/// A comparison binds looser: this is `(flags & mask) == 0`.
has_none :: proc(flags: Int, mask: Int) Int ->
    if flags & mask == 0 ->
        return 1
    return 0

check_and :: proc() Int ->
    wrong := 0
    wrong += check("12 & 10 is %lld", and_int(12, 10), 8)
    wrong += check("-1 & 5 is %lld", and_int(-1, 5), 5)
    wrong += check("the I32 -6 & -3 is %lld", and_i32(-6, -3), -8)
    wrong += check("the high half of the U32 0xABCD1234 is %lld", and_u32(0xABCD_1234), 2882338816)
    wrong += check("the U64 255 & 12 is %lld", and_u64(255, 12), 12)
    wrong += check("the low half of the Byte 0xA7 is %lld", and_byte(0xA7), 7)
    wrong += check("READ_WRITE & WRITE is WRITE: %lld", is_permission(and_permission(.READ_WRITE, .WRITE), .WRITE), 1)
    wrong += check("READ_WRITE allows READ: %lld", allows(.READ_WRITE, .READ), 1)
    wrong += check("READ allows WRITE: %lld", allows(.READ, .WRITE), 0)
    wrong += check("the constant 0xFF & 0x3C is %lld", AND_MASK, 60)
    wrong += check("4 | 3 & 1 is %lld", or_of_and(4, 3, 1), 5)
    wrong += check("2 + 3 & 1 is %lld", add_of_and(2, 3, 1), 3)
    wrong += check("6 & 3 * 2 is %lld", and_then_multiply(6, 3, 2), 4)
    wrong += check("5 & 2 == 0 is %lld", has_none(5, 2), 1)
    wrong += check("5 & 4 == 0 is %lld", has_none(5, 4), 0)
    return wrong

// `&~` has the bits that are set in the first operand and not in the second one.

AND_NOT_MASK :: 0xFF &~ 0x3C

and_not_int :: proc(a: Int, b: Int) Int ->
    return a &~ b

and_not_i32 :: proc(a: I32, b: I32) Int ->
    return cast(Int)(a &~ b)

and_not_u32 :: proc(a: U32) Int ->
    return cast(Int)(a &~ 0xFFFF)

and_not_u64 :: proc(a: U64, b: U64) Int ->
    return cast(Int)(a &~ b)

and_not_byte :: proc(a: Byte) Int ->
    return cast(Int)(a &~ 0x0F)

and_not_permission :: proc(a: Permission, b: Permission) Permission ->
    return a &~ b

/// It is on a level with `&`, from the left: this is `(a &~ b) & c`.
and_not_then_and :: proc(a: Int, b: Int, c: Int) Int ->
    return a &~ b & c

check_and_not :: proc() Int ->
    wrong := 0
    wrong += check("12 &~ 10 is %lld", and_not_int(12, 10), 4)
    wrong += check("-1 &~ 5 is %lld", and_not_int(-1, 5), -6)
    wrong += check("the I32 -6 &~ -3 is %lld", and_not_i32(-6, -3), 2)
    wrong += check("the high half of the U32 0xABCD1234 is %lld", and_not_u32(0xABCD_1234), 2882338816)
    wrong += check("the U64 255 &~ 12 is %lld", and_not_u64(255, 12), 243)
    wrong += check("the high half of the Byte 0xA7 is %lld", and_not_byte(0xA7), 160)
    wrong += check("READ_WRITE &~ WRITE is READ: %lld", is_permission(and_not_permission(.READ_WRITE, .WRITE), .READ), 1)
    wrong += check("the constant 0xFF &~ 0x3C is %lld", AND_NOT_MASK, 195)
    wrong += check("15 &~ 1 & 6 is %lld", and_not_then_and(15, 1, 6), 6)
    return wrong

main :: proc() Int ->
    wrong := 0
    wrong += check_or()
    wrong += check_xor()
    wrong += check_and()
    wrong += check_and_not()
    return wrong
