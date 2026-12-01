package E0404_parameter_name_shadows

LIMIT :: 1

add :: proc(LIMIT: Int) Int ->
    return LIMIT

main :: proc() Int ->
    return 0
