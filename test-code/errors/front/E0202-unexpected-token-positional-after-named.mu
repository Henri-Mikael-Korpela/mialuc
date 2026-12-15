package positional_after_named

weigh :: proc(base: Int, step: Int = 10) Int ->
    return base + step

main :: proc() Int ->
    return weigh(base = 1, 2)
