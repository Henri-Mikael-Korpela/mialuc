package E0426_defer_statement_invalid

main :: proc() Int ->
    defer y := 1
    return 0
