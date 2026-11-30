// The shifts, which move the bits of an integer by a count of places. The result has the type of
// the integer that is shifted, and the count is an integer of any type. A bit that is moved past
// the highest one is lost, and a count as large as the width of the type gives 0. A count that is
// below zero stops the program.

package shift_operators

// `<<` moves the bits toward the highest one.

/// Constants that are worked out when the program is compiled.
KILOBYTE :: 1 << 10
ONE : U32 : 1

shift_left :: proc(number: Int, count: Int) Int ->
    return number << count

shift_left_i32 :: proc(number: Int, count: Int) Int ->
    return cast(Int)(int_to_i32(number) << count)

shift_left_u32 :: proc(count: Int) Int ->
    return cast(Int)(ONE << count)

shift_left_u64 :: proc(number: Int, count: Int) Int ->
    return cast(Int)(cast(U64)number << cast(U64)count)

/// Shifts the `Byte` that the number is, or gives -1 when it is none.
shift_left_byte :: proc(number: Int, count: Int) Int ->
    byte, is_byte := try_int_to_byte(number)
    if not is_byte ->
        return -1
    return cast(Int)(byte << count)

/// The count is of any integer type, here an `I32` and a `Byte`.
shift_left_by_i32 :: proc(number: Int, count: Int) Int ->
    return number << int_to_i32(count)

shift_left_by_byte :: proc(number: Int) Int ->
    count : Byte = 20
    return number << count

shift_constant :: proc() Int ->
    return KILOBYTE

/// `<<` binds tighter than `-`: this is `(1 << n) - 1`, the number whose lowest `n` bits are set.
low_bits :: proc(n: Int) Int ->
    return 1 << n - 1

/// And tighter than `+`: this is `a + (b << c)`.
add_of_shift :: proc(a: Int, b: Int, c: Int) Int ->
    return a + b << c

/// It is on a level with `*`, from the left: this is `(a << b) * c`.
shift_then_multiply :: proc(a: Int, b: Int, c: Int) Int ->
    return a << b * c

// `>>` moves the bits toward the lowest one. A signed number keeps its sign, and an unsigned one
// takes zeros at the top.

NEGATIVE_HALF :: -7 >> 1

shift_right :: proc(number: Int, count: Int) Int ->
    return number >> count

shift_right_i32 :: proc(number: Int, count: Int) Int ->
    return cast(Int)(int_to_i32(number) >> count)

/// The `U32` that is shifted has every bit set.
shift_right_u32 :: proc(count: Int) Int ->
    all : U32 = 0xFFFF_FFFF
    return cast(Int)(all >> count)

shift_right_u64 :: proc(number: Int, count: Int) Int ->
    return cast(Int)(cast(U64)number >> count)

shift_right_byte :: proc(number: Int, count: Int) Int ->
    byte, is_byte := try_int_to_byte(number)
    if not is_byte ->
        return -1
    return cast(Int)(byte >> count)

shift_negative_constant :: proc() Int ->
    return NEGATIVE_HALF

/// `>>` binds tighter than `+`: this is `a + (b >> c)`.
add_of_right_shift :: proc(a: Int, b: Int, c: Int) Int ->
    return a + b >> c

// Hashes and random numbers of 32 bits, which multiply, `~` and the shifts of a `U32` make. The
// results are the ones that JavaScript gives for the same steps, see the client.

FNV_PRIME : U32 : 16777619
FNV_START : U32 : 2166136261
MIX_FIRST : U32 : 0x85EBCA6B
MIX_SECOND : U32 : 0xC2B2AE35

/// The next number of the generator that is called xorshift32.
next_random :: proc(state: U32) U32 ->
    x := state ~ (state << 13)
    x = x ~ (x >> 17)
    return x ~ (x << 5)

/// The hash FNV-1a of 32 bits of the bytes of a text that is written here.
hash_of_name :: proc() U32 ->
    // The bytes of mialu.
    name := [5]Byte { 109, 105, 97, 108, 117 }
    hash := FNV_START
    for value in name ->
        hash = (hash ~ cast(U32)value) * FNV_PRIME
    return hash

/// The last step of the hash MurmurHash3, which mixes the bits of a number.
mix :: proc(number: U32) U32 ->
    x := number ~ (number >> 16)
    x = x * MIX_FIRST
    x = x ~ (x >> 13)
    x = x * MIX_SECOND
    return x ~ (x >> 16)
