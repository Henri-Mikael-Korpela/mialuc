package argument_name_unsupported

weigh :: proc(base: Int, step: Int) Int ->
    return base + step

main :: proc() Int ->
    through : ^proc(Int, Int) Int = weigh
    return through(1, step = 3)
