package errors

main :: proc() Int ->
    ready := true
    both := ready | false
    return 0
