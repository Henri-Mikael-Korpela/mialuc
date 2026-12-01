package E0422_label_duplicate

main :: proc() Int ->
    :outer ->
        :outer ->
            break outer
    return 0
