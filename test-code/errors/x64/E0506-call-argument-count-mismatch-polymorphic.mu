package E0506_call_argument_count_mismatch_polymorphic

twice :: proc(value: $T) T ->
    return value + value

main :: proc() Int ->
    return twice(1, "a")
