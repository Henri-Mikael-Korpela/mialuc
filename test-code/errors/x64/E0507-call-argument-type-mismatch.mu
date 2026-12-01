package E0507_call_argument_type_mismatch

add :: proc(a: Int, b: Int) Int ->
    return a + b

main :: proc() Int ->
    x := add(1, "b")
    return 0
