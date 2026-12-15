package argument_missing

weigh :: proc(base: Int, step: Int, bonus: Int = 100) Int ->
    return base + step + bonus

main :: proc() Int ->
    return weigh(1, bonus = 3)
