package E0509_call_target_not_pointer

main :: proc() Int ->
    n := 3
    x := n()
    return 0
