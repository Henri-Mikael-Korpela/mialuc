package E0124_string_literal_escape_invalid

main :: proc() Int ->
    x := "a\qb"
    return 0
