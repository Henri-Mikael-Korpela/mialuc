package errors

main :: proc() Int ->
    number := 65
    value := try_int_to_byte(number)
    return 0
