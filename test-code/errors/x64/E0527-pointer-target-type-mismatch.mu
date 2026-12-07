package E0527_pointer_target_type_mismatch

main :: proc() Int ->
    x := 3
    p := @x
    p^ = "a"
    return 0
