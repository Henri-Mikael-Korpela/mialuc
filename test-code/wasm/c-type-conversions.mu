// The built-in procedures `try_..._to_c_...` make a value of a type of C of a number that is known
// only when the program runs, and say whether there is one.

package c_type_conversions

/// The largest `F32`, and the `F64` that follows it, which has no `C_Float`.
LARGEST : F64 : 340282346638528859811704183484516925440.0
ABOVE_LARGEST : F64 : 340282346638528897590636046441678635008.0

/// The `C_Int` that has the number, or `otherwise` when there is none.
int_of :: proc(number: I64, otherwise: C_Int) C_Int ->
    result, is_ok := try_i64_to_c_int(number)
    if is_ok ->
        return result
    return otherwise

unsigned_of :: proc(number: U64, otherwise: C_UInt) C_UInt ->
    result, is_ok := try_u64_to_c_uint(number)
    if is_ok ->
        return result
    return otherwise

float_of :: proc(number: F64, otherwise: C_Float) C_Float ->
    result, is_ok := try_f64_to_c_float(number)
    if is_ok ->
        return result
    return otherwise

/// A value that has none is 0.
rejected_values :: proc() Int ->
    integer, _ := try_i64_to_c_int(2147483648)
    unsigned, _ := try_u64_to_c_uint(4294967296)
    float, _ := try_f64_to_c_float(ABOVE_LARGEST)
    if integer == 0 and unsigned == 0 and float == 0 ->
        return 1
    return 0

limits_of_floats :: proc() Int ->
    zero : F64 = 0.0
    infinity := 1.0 / zero
    count := 0
    _, is_largest := try_f64_to_c_float(LARGEST)
    if is_largest ->
        count += 1
    _, is_above := try_f64_to_c_float(ABOVE_LARGEST)
    if not is_above ->
        count += 1
    _, is_below := try_f64_to_c_float(zero - ABOVE_LARGEST)
    if not is_below ->
        count += 1
    _, is_infinite := try_f64_to_c_float(zero - infinity)
    if is_infinite ->
        count += 1
    value, is_ok := try_f64_to_c_float(zero / zero)
    if is_ok and value not= value ->
        count += 1
    return count

/// Every number of these types has a value of the type of C.
always_fit :: proc() Int ->
    single : F32 = 6.25
    small : I32 = -2147483648
    large : U32 = 4294967295
    float, is_float := try_f32_to_c_float(single)
    wide, is_wide := try_f32_to_c_double(single)
    double, is_double := try_f64_to_c_double(0.1)
    integer, is_integer := try_i32_to_c_int(small)
    unsigned, is_unsigned := try_u32_to_c_uint(large)
    count := 0
    if is_float and float == 6.25 ->
        count += 1
    if is_wide and wide == 6.25 ->
        count += 1
    if is_double and double == 0.1 ->
        count += 1
    if is_integer and integer == -2147483648 ->
        count += 1
    if is_unsigned and unsigned == 4294967295 ->
        count += 1
    try_i32_to_c_int(small)
    return count
