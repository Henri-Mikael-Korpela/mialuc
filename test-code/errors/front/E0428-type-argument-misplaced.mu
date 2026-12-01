package E0428_type_argument_misplaced

twice :: proc(value: Int) Int ->
    return value * 2

main :: proc() Int ->
    return twice(^Int)
