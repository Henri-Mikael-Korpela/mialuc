package default_not_literal

limit :: 10

weigh :: proc(base: Int, step: Int = limit) Int ->
    return base + step
