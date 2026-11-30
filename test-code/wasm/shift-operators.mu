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
