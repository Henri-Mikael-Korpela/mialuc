package E0421_jump_out_of_defer

main :: proc() Int ->
    :outer for i in 0..<3 ->
        defer ->
            break outer
    return 0
