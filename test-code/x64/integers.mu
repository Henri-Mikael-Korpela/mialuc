// Integers: their literals, and `I32`, `I64`, `U32` and `U64`. The exit code of the program is the
// number of wrong results, 0.

package integers

import foreign libc

foreign libc ->
    printf :: proc(format: C_Str, number: Int) Int -> ...
    puts :: proc(content: C_Str) Int -> ...
    abs :: proc(number: I32) I32 -> ...
    atoi :: proc(text: C_Str) I32 -> ...
    _abs64 :: proc(number: I64) I64 -> ...
    _atoi64 :: proc(text: C_Str) I64 -> ...
    strnlen :: proc(text: C_Str, size_max: I64) I64 -> ...
    _rotl :: proc(number: U32, shift: I32) U32 -> ...
    strlen :: proc(text: C_Str) U64 -> ...

check :: proc(format: C_Str, number: Int, expected: Int) Int ->
    printf(format, number)
    if number == expected ->
        puts("")
        return 0
    puts(" (wrong)")
    return 1

/// A `Bool` as 1 or 0.
flag :: proc(is_true: Bool) Int ->
    if is_true ->
        return 1
    return 0

// Integer literals in decimal, binary after `0b` and hexadecimal after `0x`, with underscores as
// digit separators between two digits. Each is printed in decimal, so that the output shows that
// every form is the same Int.

/// Prints a line that has the number in it, where the format has `%lld`.
show :: proc(format: C_Str, number: Int) Int ->
    printf(format, number)
    puts(str_to_c_str(""))
    return number

/// Prints the literals, and returns the one of the number 42.
show_literals :: proc() Int ->
    show(str_to_c_str("0b100 is %lld"), 0b100)
    show(str_to_c_str("42 is %lld"), 42)
    show(str_to_c_str("0xFF is %lld"), 0xFF)
    show(str_to_c_str("0xcafe is %lld"), 0xcafe)
    show(str_to_c_str("0b1111_0000 is %lld"), 0b1111_0000)
    show(str_to_c_str("1_000_001 is %lld"), 1_000_001)
    show(str_to_c_str("0xFF_FF is %lld"), 0xFF_FF)

    // A literal above 32 bits is loaded whole, as every Int is 64 bits.
    largest := 0x7FFF_FFFF_FFFF_FFFF
    show(str_to_c_str("0x7FFF_FFFF_FFFF_FFFF is %lld"), largest)

    // A signed integer literal has a minus sign directly before its digits, in any form.
    show(str_to_c_str("-5 is %lld"), -5)
    show(str_to_c_str("-112 is %lld"), -112)
    show(str_to_c_str("-0x10 is %lld"), -0x10)
    show(str_to_c_str("-0b101 is %lld"), -0b101)
    show(str_to_c_str("-9_223_372_036_854_775_807 is %lld"), -9_223_372_036_854_775_807)

    // Where an operand is expected a minus sign starts a literal, and between two operands it is
    // the subtraction, whether or not there is a space after it.
    base := 10
    show(str_to_c_str("3 * -4 is %lld"), 3 * -4)
    show(str_to_c_str("base - -2 is %lld"), base - -2)
    show(str_to_c_str("base -5 + base-1 is %lld"), base -5 + base-1)

    exit_code : Int = 0x2A
    return exit_code

// `I32` is a 32-bit integer with a sign, from -2147483648 to 2147483647. It is a type of its own: it
// is not converted implicitly, so an `Int` is not an `I32`, and the arithmetic of two of them is
// an `I32` that wraps around in 32 bits, where an `Int` wraps in 64. A literal that fits is an
// `I32` where one is wanted. The procedures of the C library that take and give an `int` are the
// ones that it is for.

LIMIT : I32 : 2147483647
SMALLEST : I32 : -2147483648
STEP :: 1000

Counter :: struct ->
    count: I32
    step: I32

global_counter #(static) : I32 = 7

add_i32 :: proc(a: I32, b: I32) I32 ->
    return a + b

/// The number of an `I32`, which is what `check` takes.
i32_as_int :: proc(number: I32) Int ->
    return cast(Int)number

/// The number of wrong results of `I32`.
check_i32 :: proc() Int ->
    wrong := 0

    // Literals and constants.
    a : I32 = 40
    b := add_i32(a, 2)
    wrong += check("40 + 2 is %lld", cast(Int)b, 42)
    wrong += check("LIMIT is %lld", cast(Int)LIMIT, 2147483647)
    wrong += check("SMALLEST is %lld", cast(Int)SMALLEST, -2147483648)
    c : I32 = STEP
    wrong += check("STEP is %lld", cast(Int)c, 1000)
    wrong += check("global is %lld", cast(Int)global_counter, 7)

    // Arithmetic wraps around in 32 bits, and a result is kept as the number with its sign.
    top : I32 = LIMIT
    over := top + 1
    wrong += check("LIMIT + 1 is %lld", cast(Int)over, -2147483648)
    under : I32 = SMALLEST
    below := under - 1
    wrong += check("SMALLEST - 1 is %lld", cast(Int)below, 2147483647)
    big : I32 = 65536
    square := big * big
    wrong += check("65536 * 65536 is %lld", cast(Int)square, 0)
    product : I32 = 46341
    product = product * product
    wrong += check("46341 * 46341 wraps to %lld", cast(Int)product, -2147479015)

    // Division goes toward zero, and the order is the one of the numbers with their signs.
    seven : I32 = 7
    minus : I32 = -7
    wrong += check("7 / 2 is %lld", i32_as_int(seven / 2), 3)
    wrong += check("-7 / 2 is %lld", i32_as_int(minus / 2), -3)
    wrong += check("-7 + 7 is %lld", i32_as_int(minus + seven), 0)
    is_less := minus < seven
    is_more := minus > seven
    wrong += check("-7 < 7 is %lld", flag(is_less), 1)
    wrong += check("-7 > 7 is %lld", flag(is_more), 0)
    wrong += check("-7 == -7 is %lld", flag(minus == -7), 1)
    wrong += check("7 not= 8 is %lld", flag(seven not= 8), 1)
    wrong += check("LIMIT >= 1 is %lld", flag(top >= 1), 1)
    wrong += check("SMALLEST <= 1 is %lld", flag(under <= 1), 1)

    // Compound assignment, also of a field and an element.
    n : I32 = 10
    n += 5
    n -= 3
    n *= 4
    n /= 6
    wrong += check("compound is %lld", cast(Int)n, 8)
    counter := Counter { count = 1, step = 2 }
    counter.count += counter.step
    counter.count *= 10
    wrong += check("field is %lld", cast(Int)counter.count, 30)
    values := [const]I32 { 5, 6, 7 }
    values[1] += 10
    wrong += check("element is %lld", cast(Int)values[1], 16)
    sum : I32 = 0
    for value in values ->
        sum += value
    wrong += check("sum is %lld", cast(Int)sum, 28)
    pointer := %n
    pointer^ += 1
    wrong += check("through a pointer is %lld", cast(Int)n, 9)

    // Casts: an I32 is made an Int, a float and an I32 of a Byte or a Rune, and an Int needs a
    // check, which int_to_i32 makes.
    wide := cast(Int)under
    wrong += check("cast to Int is %lld", wide, -2147483648)
    byte_value : Byte = 200
    wrong += check("cast of a Byte is %lld", i32_as_int(cast(I32)byte_value), 200)
    wrong += check("cast of a Rune is %lld", i32_as_int(cast(I32)'A'), 65)
    narrow := int_to_i32(123456)
    wrong += check("int_to_i32 is %lld", cast(Int)narrow, 123456)
    negative := int_to_i32(0 - 5)
    wrong += check("int_to_i32 of a negative is %lld", cast(Int)negative, -5)
    edge := int_to_i32(2147483647)
    wrong += check("int_to_i32 of the largest is %lld", cast(Int)edge, 2147483647)
    low_edge := int_to_i32(0 - 2147483648)
    wrong += check("int_to_i32 of the smallest is %lld", cast(Int)low_edge, -2147483648)
    real := cast(F64)seven / 2.0
    scaled_real := real * 10.0
    scaled := cast(Int)scaled_real
    wrong += check("float of an I32 is %lld", scaled, 35)

    // The C library: an `int` goes in and comes out as an I32, also when it is negative.
    wrong += check("abs of -5 is %lld", cast(Int)abs(-5), 5)
    wrong += check("abs of a variable is %lld", cast(Int)abs(minus), 7)
    wrong += check("atoi of -12 is %lld", cast(Int)atoi("-12"), -12)
    wrong += check("atoi sign is %lld", i32_as_int(atoi("-12") + 20), 8)
    return wrong

// `I64` is a signed 64-bit integer, the size of an `Int`, and a type of its own: nothing is converted
// to it or from it implicitly, so an `Int` is not an `I64`, and the arithmetic of two of them is an
// `I64` that wraps around in 64 bits. A literal is an `I64` where one is wanted. It is the
// `long long`, `int64_t` and `size_t` of the C library, when a procedure should say so, and it is
// cast to and from an `Int`, an `I32`, a `Byte` and a float.

BIG_I64 : I64 : 9223372036854775807
LOWEST : I64 : -9223372036854775807 - 1

Account :: struct ->
    balance: I64
    fee: I64

i64_as_int :: proc(number: I64) Int ->
    return cast(Int)number

add_i64 :: proc(a: I64, b: I64) I64 ->
    return a + b

/// The number of wrong results of `I64`.
check_i64 :: proc() Int ->
    wrong := 0

    // Literals and constants.
    a : I64 = 40
    b := add_i64(a, 2)
    wrong += check("40 + 2 is %lld", i64_as_int(b), 42)
    wrong += check("BIG is %lld", i64_as_int(BIG_I64), 9223372036854775807)
    lowest := i64_as_int(LOWEST)
    wrong += check("LOWEST is %lld", lowest + 9223372036854775807, -1)
    step : I64 = STEP
    wrong += check("STEP is %lld", i64_as_int(step), 1000)
    wrong += check("a large literal is %lld", i64_as_int(add_i64(5000000000, 1)), 5000000001)

    // Arithmetic wraps around in 64 bits.
    top : I64 = BIG_I64
    over := top + 1
    wrapped := i64_as_int(over)
    wrong += check("BIG + 1 is %lld", wrapped + 9223372036854775807, -1)
    bottom : I64 = LOWEST
    below := bottom - 1
    wrong += check("LOWEST - 1 is %lld", i64_as_int(below), 9223372036854775807)

    // Division goes toward zero, and the order is the one of the numbers with their signs.
    seven : I64 = 7
    minus : I64 = -7
    wrong += check("7 / 2 is %lld", i64_as_int(seven / 2), 3)
    wrong += check("-7 / 2 is %lld", i64_as_int(minus / 2), -3)
    wrong += check("-7 * 3 is %lld", i64_as_int(minus * 3), -21)
    wrong += check("-7 < 7 is %lld", flag(minus < seven), 1)
    wrong += check("-7 > 7 is %lld", flag(minus > seven), 0)
    wrong += check("-7 == -7 is %lld", flag(minus == -7), 1)
    wrong += check("7 not= 8 is %lld", flag(seven not= 8), 1)
    wrong += check("BIG >= 1 is %lld", flag(top >= 1), 1)
    wrong += check("LOWEST <= 1 is %lld", flag(bottom <= 1), 1)

    // Compound assignment, also of a field and an element.
    n : I64 = 10
    n += 5
    n -= 3
    n *= 4
    n /= 6
    wrong += check("compound is %lld", i64_as_int(n), 8)
    account := Account { balance = 100, fee = 3 }
    account.balance -= account.fee
    account.balance *= 2
    wrong += check("field is %lld", i64_as_int(account.balance), 194)
    values := [const]I64 { 5000000000, 6, 7 }
    values[1] += 10
    wrong += check("element is %lld", i64_as_int(values[1]), 16)
    sum : I64 = 0
    for value in values ->
        sum += value
    wrong += check("sum is %lld", i64_as_int(sum), 5000000023)
    pointer := %n
    pointer^ += 1
    wrong += check("through a pointer is %lld", i64_as_int(n), 9)

    // Casts: an I64 and an Int are each cast to the other, an I32 and a Byte are cast to an I64,
    // and an I64 is made an I32 by int_to_i32, which traps when the number does not fit.
    whole : Int = 12345678901
    as_i64 := cast(I64)whole
    wrong += check("Int to I64 is %lld", i64_as_int(as_i64), 12345678901)
    back := cast(Int)as_i64
    wrong += check("I64 to Int is %lld", back, 12345678901)
    small : I32 = -9
    wrong += check("I32 to I64 is %lld", i64_as_int(cast(I64)small), -9)
    byte_value : Byte = 200
    wrong += check("Byte to I64 is %lld", i64_as_int(cast(I64)byte_value), 200)
    fits := int_to_i32(seven)
    wrong += check("I64 to I32 is %lld", cast(Int)fits, 7)
    real := cast(F64)minus / 2.0
    scaled_real := real * 10.0
    wrong += check("float of an I64 is %lld", cast(Int)scaled_real, -35)
    from_float := cast(I64)scaled_real
    wrong += check("I64 of a float is %lld", i64_as_int(from_float), -35)

    // The C library: a `long long` and a `size_t` go in and come out as an I64.
    wrong += check("_abs64 of -5 is %lld", i64_as_int(_abs64(-5)), 5)
    wrong += check("_abs64 of a variable is %lld", i64_as_int(_abs64(minus)), 7)
    wrong += check("_atoi64 of a large number is %lld", i64_as_int(_atoi64("-5000000000")), -5000000000)
    wrong += check("strnlen is %lld", i64_as_int(strnlen("Hello", 16)), 5)
    return wrong

// `U32` and `U64` are unsigned integers of 32 and 64 bits, and types of their own: nothing is
// converted to them or from them implicitly. Their arithmetic wraps around in their bits, a
// division and a comparison are the unsigned ones, a literal is one where one is wanted, and a
// constant can have the type. They are the `unsigned int`, `DWORD` and `size_t` of the C library,
// when a procedure should say so.

HIGHEST : U32 : 4294967295
BIG_U64 : U64 : 9223372036854775807

Packet :: struct ->
    size: U32
    offset: U64

u32_as_int :: proc(number: U32) Int ->
    return cast(Int)number

u64_as_int :: proc(number: U64) Int ->
    return cast(Int)number

add_u32 :: proc(a: U32, b: U32) U32 ->
    return a + b

/// The number of wrong results of `U32` and `U64`.
check_unsigned :: proc() Int ->
    wrong := 0

    // Literals and constants.
    a : U32 = 40
    wrong += check("40 + 2 is %lld", u32_as_int(add_u32(a, 2)), 42)
    wrong += check("HIGHEST is %lld", u32_as_int(HIGHEST), 4294967295)
    wrong += check("BIG is %lld", u64_as_int(BIG_U64), 9223372036854775807)
    step : U32 = STEP
    wrong += check("STEP is %lld", u32_as_int(step), 1000)

    // The arithmetic wraps around in 32 bits, and the number is never negative.
    highest : U32 = HIGHEST
    zero : U32 = 0
    wrong += check("HIGHEST + 1 wraps to %lld", u32_as_int(highest + 1), 0)
    wrong += check("0 - 1 wraps to %lld", u32_as_int(zero - 1), 4294967295)
    wrong += check("HIGHEST * 2 wraps to %lld", u32_as_int(highest * 2), 4294967294)

    // The order and the division are unsigned: 3000000000 is above 5, and half of it is 1500000000.
    large : U32 = 3000000000
    small : U32 = 5
    wrong += check("3000000000 > 5 is %lld", flag(large > small), 1)
    wrong += check("5 < 3000000000 is %lld", flag(small < large), 1)
    wrong += check("3000000000 / 2 is %lld", u32_as_int(large / 2), 1500000000)
    wrong += check("3000000000 >= HIGHEST is %lld", flag(large >= highest), 0)

    // The same in 64 bits: twice the largest number of an Int is still a number, which is above it.
    top : U64 = BIG_U64
    twice := top + top
    wrong += check("BIG + BIG > BIG is %lld", flag(twice > top), 1)
    wrong += check("(BIG + BIG) / 2 is %lld", u64_as_int(twice / 2), 9223372036854775807)
    zero_64 : U64 = 0
    wrong += check("0 - 1 > BIG is %lld", flag(zero_64 - 1 > top), 1)
    wrong += check("0 - 1 <= BIG is %lld", flag(zero_64 - 1 <= top), 0)

    // The operators of assignment.
    n : U32 = 10
    n += 5
    n -= 3
    n *= 4
    n /= 6
    wrong += check("10 + 5 - 3 * 4 / 6 is %lld", u32_as_int(n), 8)
    m : U64 = 10
    m -= 11
    wrong += check("10 - 11 > BIG is %lld", flag(m > top), 1)
    m /= 2
    wrong += check("(10 - 11) / 2 is %lld", u64_as_int(m), 9223372036854775807)

    // Casts: a negative number is the number that has its bits, a Byte and a Rune always fit in a
    // U32, and a U32 is an Int or a float.
    minus : Int = -1
    wrong += check("cast(U64)-1 is %lld", u64_as_int(cast(U64)minus), -1)
    wrong += check("cast(U64)-1 > BIG is %lld", flag(cast(U64)minus > top), 1)
    byte_value : Byte = 200
    wrong += check("cast(U32) of a Byte is %lld", u32_as_int(cast(U32)byte_value), 200)
    wrong += check("cast(U32) of a Rune is %lld", u32_as_int(cast(U32)'A'), 65)
    wrong += check("cast(Int) of a U32 is %lld", cast(Int)large, 3000000000)
    as_float := cast(F64)large
    wrong += check("cast(F64) of a U32 is %lld", cast(Int)as_float, 3000000000)

    // Fields of a struct, and procedures of the C library that take and give them.
    packet := Packet { size = 3000000000, offset = 9000000000 }
    packet.size += 1
    packet.offset /= 3
    wrong += check("a packet has the size %lld", u32_as_int(packet.size), 3000000001)
    wrong += check("a packet has the offset %lld", u64_as_int(packet.offset), 3000000000)
    wrong += check("1 rotated by 31 bits is %lld", u32_as_int(_rotl(1, 31)), 2147483648)
    wrong += check("2147483648 rotated by 1 bit is %lld", u32_as_int(_rotl(2147483648, 1)), 1)
    wrong += check("strlen is %lld", u64_as_int(strlen("hello")), 5)

    return wrong

main :: proc() Int ->
    wrong := 0
    if show_literals() not= 42 ->
        wrong += 1
    wrong += check_i32()
    wrong += check_i64()
    wrong += check_unsigned()
    return wrong
