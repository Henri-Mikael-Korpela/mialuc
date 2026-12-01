package E0423_label_not_loop

main :: proc() Int ->
    :outer ->
        for i in 0..<3 ->
            continue outer
    return 0
