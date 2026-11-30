// The bitwise operators, which work on the bits of two integers of one type, or of two members of
// one enum, whose result has their type. A signed integer is the bits of its two's complement, so
// -1 has every bit set.

package bitwise_operators

/// What a user may do with a file. The numbers of the members are 0, 1, 2, 3 and 4, so each of
/// READ, WRITE and EXECUTE has one bit of its own, and READ_WRITE has the bits of two of them.
Permission :: enum Int ->
    NOTHING
    READ
    WRITE
    READ_WRITE
    EXECUTE

/// The number of a permission, which a match statement finds, or -1 for a value that has the bits
/// of no member.
number_of :: proc(permission: Permission) Int ->
    match permission ->
        case .NOTHING ->
            return 0
        case .READ ->
            return 1
        case .WRITE ->
            return 2
        case .READ_WRITE ->
            return 3
        case .EXECUTE ->
            return 4
    return -1

// `|` has the bits that are set in either operand.

/// A constant that is worked out when the program is compiled.
FLAGS :: 0x0F | 0x30

or_int :: proc(a: Int, b: Int) Int ->
    return a | b

or_i32 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(int_to_i32(a) | int_to_i32(b))

/// The two numbers are made `U32` values from bytes, which a `U32` holds.
or_u32 :: proc(low: Byte) Int ->
    high : U32 = 0xF0000000
    return cast(Int)(high | cast(U32)low)

or_i64 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(cast(I64)a | cast(I64)b)

or_u64 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(cast(U64)a | cast(U64)b)

/// An untyped number is a `Byte` next to one. A `Byte` is made of an `Int` with `try_int_to_byte`.
or_byte :: proc(a: Int, b: Int) Int ->
    first, is_first := try_int_to_byte(a)
    second, is_second := try_int_to_byte(b)
    if not (is_first and is_second) ->
        return -1
    return cast(Int)(first | second | 0x40)

or_read_write :: proc() Int ->
    return number_of(Permission.READ | Permission.WRITE)

/// A member that is written with a dot only is of the enum of the other operand.
or_execute_write :: proc() Int ->
    permission := Permission.EXECUTE
    return number_of(.WRITE | permission)

or_constant :: proc() Int ->
    return FLAGS

/// `|` binds like `+` and `-`, from the left: this is `(a | b) + c`.
or_then_add :: proc(a: Int, b: Int, c: Int) Int ->
    return a | b + c

/// `*` binds tighter: this is `a | (b * c)`.
or_and_multiply :: proc(a: Int, b: Int, c: Int) Int ->
    return a | b * c

// `~` has the bits that are set in exactly one operand.

XOR_MASK :: 0xFF ~ 0x0F

xor_int :: proc(a: Int, b: Int) Int ->
    return a ~ b

xor_i32 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(int_to_i32(a) ~ int_to_i32(b))

/// Flips every bit of a `U32` that is made of a byte.
xor_u32 :: proc(low: Byte) Int ->
    return cast(Int)(cast(U32)low ~ 0xFFFF_FFFF)

xor_u64 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(cast(U64)a ~ cast(U64)b)

/// Flips every bit of the `Byte` that the number is, or gives -1 when it is none.
xor_byte :: proc(number: Int) Int ->
    byte, is_byte := try_int_to_byte(number)
    if not is_byte ->
        return -1
    return cast(Int)(byte ~ 0xFF)

xor_read_write :: proc() Int ->
    return number_of(Permission.READ_WRITE ~ Permission.WRITE)

xor_constant :: proc() Int ->
    return XOR_MASK

/// `~` and `|` are on one level, from the left: this is `(a ~ b) | c`.
xor_then_or :: proc(a: Int, b: Int, c: Int) Int ->
    return a ~ b | c

// `&` has the bits that are set in both operands.

AND_MASK :: 0xFF & 0x3C

and_int :: proc(a: Int, b: Int) Int ->
    return a & b

and_i32 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(int_to_i32(a) & int_to_i32(b))

/// The high half of a `U32` that has every bit set but those of a byte.
and_u32 :: proc(low: Byte) Int ->
    return cast(Int)((cast(U32)low ~ 0xFFFF_FFFF) & 0xFFFF_0000)

and_u64 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(cast(U64)a & cast(U64)b)

/// The low half of the `Byte` that the number is, or -1 when it is none.
and_byte :: proc(number: Int) Int ->
    byte, is_byte := try_int_to_byte(number)
    if not is_byte ->
        return -1
    return cast(Int)(byte & 0x0F)

and_read_write :: proc() Int ->
    return number_of(Permission.READ_WRITE & Permission.WRITE)

and_constant :: proc() Int ->
    return AND_MASK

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
has_none :: proc(flags: Int, mask: Int) Bool ->
    return flags & mask == 0

// `&~` has the bits that are set in the first operand and not in the second one.

AND_NOT_MASK :: 0xFF &~ 0x3C

and_not_int :: proc(a: Int, b: Int) Int ->
    return a &~ b

and_not_i32 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(int_to_i32(a) &~ int_to_i32(b))

and_not_u32 :: proc(low: Byte) Int ->
    return cast(Int)((cast(U32)low ~ 0xFFFF_FFFF) &~ 0xFFFF)

and_not_u64 :: proc(a: Int, b: Int) Int ->
    return cast(Int)(cast(U64)a &~ cast(U64)b)

/// The high half of the `Byte` that the number is, or -1 when it is none.
and_not_byte :: proc(number: Int) Int ->
    byte, is_byte := try_int_to_byte(number)
    if not is_byte ->
        return -1
    return cast(Int)(byte &~ 0x0F)

and_not_read_write :: proc() Int ->
    return number_of(Permission.READ_WRITE &~ Permission.WRITE)

and_not_constant :: proc() Int ->
    return AND_NOT_MASK

/// It is on a level with `&`, from the left: this is `(a &~ b) & c`.
and_not_then_and :: proc(a: Int, b: Int, c: Int) Int ->
    return a &~ b & c
