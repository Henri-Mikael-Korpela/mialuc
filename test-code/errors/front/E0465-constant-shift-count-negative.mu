package E0465_constant_shift_count_negative

main :: proc() Int ->
    x := 1
    y := x << (2 - 3)
    return 0
