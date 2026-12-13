package E0522_match_pattern_variable_type

main :: proc() Int ->
    name := "a"
    number := 1
    match name ->
        case number ->
            return 1
        case ->
            return 0
