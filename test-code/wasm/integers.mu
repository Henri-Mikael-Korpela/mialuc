// Integers: their literals, and `I32`, `I64`, `U32` and `U64`.

package integers

import foreign js "functions"

foreign js ->
    average :: proc(a: I32, b: I32) I32 -> ...
    double :: proc(n: I64) I64 -> ...
    halve :: proc(n: U32) U32 -> ...

// Integer literals: decimal, binary after `0b` and hexadecimal after `0x`. An underscore is a digit
// separator between two digits, which only makes a long number easier to read. Every form is the
// same Int, so they can be mixed in arithmetic, comparisons, array lengths, Bytes and global
// variables.

integer_binary_literal :: proc() Int ->
    return 0b100

integer_decimal_literal :: proc() Int ->
    return 42

integer_hexadecimal_literal :: proc() Int ->
    return 0xFF

/// The digits of a hexadecimal literal can be lowercase too.
integer_hexadecimal_literal_lowercase :: proc() Int ->
    return 0xcafe

integer_binary_literal_with_digit_separator :: proc() Int ->
    return 0b1111_0000

integer_decimal_literal_with_digit_separator :: proc() Int ->
    return 1_000_001 // One million and one

integer_hexadecimal_literal_with_digit_separator :: proc() Int ->
    return 0xFF_FF

/// A separator can be between any two digits, not only every three or four of them.
irregular_digit_separators :: proc() Int ->
    return 1_2_3_4

/// The largest Int, which is 2 to the power of 63 minus 1, in decimal and in hexadecimal.
largest_decimal :: proc() Int ->
    return 9_223_372_036_854_775_807

largest_hexadecimal :: proc() Int ->
    return 0x7FFF_FFFF_FFFF_FFFF

/// Zero in each form.
zeros_are_equal :: proc() Bool ->
    return 0 == 0b0 and 0 == 0x0

/// The forms are the same Int, so they can be mixed in one expression.
mixed_arithmetic :: proc() Int ->
    return 0b1010 + 10 + 0xA

/// A literal is compared with another of any form.
same_number_in_every_form :: proc() Bool ->
    return 0b1111_1111 == 255 and 255 == 0xFF

/// A literal from 0 to 255 is a Byte where a Byte is wanted, in any form.
hexadecimal_byte :: proc() Int ->
    b : Byte = 0xFF
    return cast(Int)b

/// The length of an array type is an integer literal, so it can be written in any form.
array_with_hexadecimal_length :: proc() Int ->
    numbers := [0x3]Int { 0x1, 0b10, 3 }
    total := 0
    for n in numbers ->
        total += n
    return total

/// The initial value of a global variable is a constant, such as a literal.
mask #(static) := 0x0F

/// Masks the lowest four bits of a number by keeping its remainder of 16, since there are no
/// bitwise operators.
lowest_four_bits :: proc(n: Int) Int ->
    divisor := mask + 1
    return n - n / divisor * divisor

/// A signed integer literal has a minus sign directly before its digits, in any form.
negative_hexadecimal :: proc() Int ->
    return -0x10

negative_decimal :: proc() Int ->
    return -112

negative_binary :: proc() Int ->
    return -0b101

/// The lowest Int that can be written as a literal, which is minus the largest Int.
lowest_literal :: proc() Int ->
    return -9_223_372_036_854_775_807

/// A signed literal is an operand, so it can be the right side of an operator, after another
/// operator, and in a variable, a comparison, an array and an argument.
signed_in_expressions :: proc() Int ->
    a := -5
    b := 3 * -4
    c := a - -2
    numbers := [const]Int { -1, -2, -3 }
    total := 0
    for n in numbers ->
        total += n
    return a + b + c + total

/// A minus sign between two operands is the subtraction, whether or not there is a space after it.
subtraction_is_not_a_literal :: proc(n: Int) Int ->
    return n -5 + n-1

/// The order of signed numbers is the signed order.
signed_comparison :: proc() Bool ->
    return -5 < -2 and -112 < 0 and -1 == 0 - 1

// `I32` is a 32-bit integer with a sign, from -2147483648 to 2147483647. It is a type of its own,
// and nothing is converted to it or from it implicitly. JavaScript passes and gets it as a plain
// number, where an `Int` is a BigInt, which is what it is for: a procedure of JavaScript that takes
// numbers of 32 bits.

LIMIT : I32 : 2147483647

/// The arithmetic of two `I32` values is an `I32`, and wraps around in 32 bits.
i32_wraps_over :: proc() I32 ->
    top : I32 = LIMIT
    return top + 1

i32_wraps_under :: proc() I32 ->
    bottom : I32 = -2147483648
    return bottom - 1

i32_product :: proc() I32 ->
    a : I32 = 46341
    return a * a

/// Division goes toward zero, and the order is the one of the numbers with their signs.
i32_divide :: proc() I32 ->
    minus : I32 = -7
    return minus / 2

i32_is_less :: proc() Bool ->
    a : I32 = -7
    b : I32 = 7
    return a < b

/// A procedure that takes and gives `I32` values, and compound assignment.
add :: proc(a: I32, b: I32) I32 ->
    return a + b

i32_accumulate :: proc() I32 ->
    n : I32 = 10
    n += 5
    n -= 3
    n *= 4
    n /= 6
    return n

/// An `I32` is made an `Int` with a cast, which keeps its sign, and an `Int` is made an `I32` by
/// `int_to_i32`, which stops the program when the number does not fit.
widen :: proc() Int ->
    n : I32 = -2147483648
    return cast(Int)n

narrow :: proc(n: Int) I32 ->
    return int_to_i32(n)

/// The foreign procedure takes two `I32` values and gives one.
i32_call_javascript :: proc() I32 ->
    return average(-10, 20)

// `I64` is a signed 64-bit integer, the size of an `Int`, and a type of its own: nothing is
// converted to it or from it implicitly. JavaScript passes and gets it as a BigInt, like an `Int`,
// and a foreign procedure that says `I64` says what it takes and gives.

BIG_I64 : I64 : 9223372036854775807

/// The arithmetic of two `I64` values is an `I64`, and wraps around in 64 bits.
i64_wraps_over :: proc() I64 ->
    top : I64 = BIG_I64
    return top + 1

/// A number that does not fit in 32 bits.
i64_large :: proc() I64 ->
    a : I64 = 5000000000
    return a * 3

i64_divide :: proc() I64 ->
    minus : I64 = -7
    return minus / 2

i64_is_less :: proc() Bool ->
    a : I64 = -7
    b : I64 = 7
    return a < b

i64_accumulate :: proc() I64 ->
    n : I64 = 10
    n += 5
    n -= 3
    n *= 4
    n /= 6
    return n

/// An `I64` and an `Int` are each cast to the other, an `I32` is cast to an `I64`, and an `I64` is
/// made an `I32` by `int_to_i32`, which stops the program when the number does not fit.
to_int :: proc(n: I64) Int ->
    return cast(Int)n

to_i64 :: proc(n: Int) I64 ->
    return cast(I64)n

from_i32 :: proc() I64 ->
    n : I32 = -2147483648
    return cast(I64)n

to_i32 :: proc(n: I64) I32 ->
    return int_to_i32(n)

/// The foreign procedure takes an `I64` and gives one, as BigInts.
i64_call_javascript :: proc() I64 ->
    return double(21)

// `U32` and `U64` are unsigned integers of 32 and 64 bits, and types of their own: nothing is
// converted to them or from them implicitly. Their arithmetic wraps around in their bits, and a
// division and a comparison are the unsigned ones. JavaScript passes and gets a `U32` as a number
// and a `U64` as a BigInt, as WebAssembly has no unsigned values: a number above 2147483647 or
// 9223372036854775807 arrives as the negative one that has the same bits, and `>>> 0` and
// `BigInt.asUintN(64, n)` bring it back.

HIGHEST : U32 : 4294967295
BIG_U64 : U64 : 9223372036854775807

/// The arithmetic of two `U32` values is a `U32`, and wraps around in 32 bits.
unsigned_wraps_over :: proc() U32 ->
    top : U32 = HIGHEST
    return top + 1

unsigned_wraps_under :: proc() U32 ->
    zero : U32 = 0
    return zero - 1

unsigned_product :: proc() U32 ->
    top : U32 = HIGHEST
    return top * 2

/// The division and the order are unsigned: 3000000000 is above 5, and half of it is 1500000000.
unsigned_divide :: proc() U32 ->
    large : U32 = 3000000000
    return large / 2

is_greater :: proc() Bool ->
    large : U32 = 3000000000
    small : U32 = 5
    return large > small

unsigned_accumulate :: proc() U32 ->
    n : U32 = 10
    n += 5
    n -= 3
    n *= 4
    n /= 6
    return n

/// The same in 64 bits: twice the largest number of an `Int` is above it, and half of that is it.
twice :: proc() U64 ->
    top : U64 = BIG_U64
    return top + top

half_of_twice :: proc() U64 ->
    top : U64 = BIG_U64
    both := top + top
    return both / 2

is_twice_greater :: proc() Bool ->
    top : U64 = BIG_U64
    both := top + top
    return both > top

below_zero :: proc() U64 ->
    zero : U64 = 0
    return zero - 1

/// A negative `Int` is the `U64` that has its bits, a `Byte` and a `Rune` fit in a `U32`, and a
/// `U32` is made an `Int` with a cast.
negative_to_u64 :: proc(n: Int) U64 ->
    return cast(U64)n

byte_to_u32 :: proc() U32 ->
    b : Byte = 200
    return cast(U32)b

rune_to_u32 :: proc() U32 ->
    return cast(U32)'A'

u32_to_int :: proc(n: U32) Int ->
    return cast(Int)n

/// A `U32` is made a float with a cast, which is exact.
u32_to_float :: proc(n: U32) F64 ->
    return cast(F64)n

Packet :: struct ->
    size: U32
    offset: U64

packet_size :: proc() U32 ->
    packet := Packet { size = 3000000000, offset = 9000000000 }
    packet.size += 1
    return packet.size

packet_offset :: proc() U64 ->
    packet := Packet { size = 3000000000, offset = 9000000000 }
    packet.offset /= 3
    return packet.offset

/// The foreign procedure takes a `U32` and gives one, as numbers.
unsigned_call_javascript :: proc() U32 ->
    return halve(3000000000)
