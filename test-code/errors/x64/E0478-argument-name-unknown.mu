package argument_name_unknown

weigh :: proc(base: Int, step: Int = 10) Int ->
    return base + step

main :: proc() Int ->
    return weigh(1, stap = 3)
