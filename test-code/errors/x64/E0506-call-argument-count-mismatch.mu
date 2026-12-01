package E0506_call_argument_count_mismatch

add :: proc(a: Int, b: Int) Int ->
    return a + b

main :: proc() Int ->
    x := add(1)
    return 0
