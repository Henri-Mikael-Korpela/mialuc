package e0202_context_as_name

take :: proc(context: Int) Int ->
    return context

main :: proc() Int ->
    return take(1)
