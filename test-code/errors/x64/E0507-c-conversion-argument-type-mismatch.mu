package E0507_c_conversion_argument_type_mismatch

main :: proc() Int ->
    number := 65
    // An `Int` is not an `I64`, and nothing is converted implicitly.
    value, is_ok := try_i64_to_c_int(number)
    return 0
