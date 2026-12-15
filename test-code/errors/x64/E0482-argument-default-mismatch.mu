package argument_default_mismatch

fade :: proc(value: Int, alpha: F64 = 1) F64 ->
    return alpha

main :: proc() Int ->
    return 0
