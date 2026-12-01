package E0529_c_conversion_one_name

main :: proc() Int ->
    number : F64 = 1.5
    value := try_f64_to_c_float(number)
    return 0
