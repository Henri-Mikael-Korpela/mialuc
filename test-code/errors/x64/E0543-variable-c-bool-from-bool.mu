package E0543_variable_c_bool_from_bool

main :: proc() Int ->
    number := 1
    ok : C_Bool = number == 1
    return 0
