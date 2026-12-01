package E0427_return_in_defer

main :: proc() Int ->
    defer ->
        return 1
    return 0
